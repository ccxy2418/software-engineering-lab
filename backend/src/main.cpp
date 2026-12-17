#include "httplib.h"
#include "service.hpp"
#include <atomic>
#include <chrono>
#include <csignal>
#include <iostream>
#include <regex>
#include <set>
#include <thread>
#include <windows.h>
#include <shellapi.h>

namespace {

volatile std::sig_atomic_t stopping = 0;

void signalHandler(int) { stopping = 1; }

}

int main() {
    try {
        // Narrow Windows argv uses the active ANSI codepage, while SQLite expects UTF-8.
        // Read UTF-16 arguments explicitly so Chinese database paths work correctly.
        int argc = 0;
        auto wide = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (!wide)
            throw std::runtime_error("Cannot read command line");
        std::vector<std::string> argv;
        for (int i = 0; i < argc; ++i) {
            int size = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, nullptr, 0, nullptr, nullptr);
            std::string value(static_cast<size_t>(size), '\0');
            WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, value.data(), size, nullptr, nullptr);
            value.pop_back();
            argv.push_back(std::move(value));
        }
        LocalFree(wide);
        std::string database = "campus.db", staticRoot;
        int port = 8080;
        bool seed = false;

        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--db" && i + 1 < argc)
                database = argv[++i];
            else if (arg == "--port" && i + 1 < argc)
                port = std::stoi(argv[++i]);
            else if (arg == "--seed")
                seed = true;
            else if (arg == "--static" && i + 1 < argc)
                staticRoot = argv[++i];
            else if (arg == "--help") {
                std::cout
                    << "campus_server [--db campus.db] [--port 8080] [--seed] [--static frontend/dist]\n"
                    << "Binds to 127.0.0.1 only. --seed adds demonstration users to an empty database.\n";
                return 0;
            } else
                throw std::runtime_error("Unknown or incomplete argument: " + arg);
        }

        if (port < 1 || port > 65535)
            throw std::runtime_error("Invalid port");

        campus::initialize(database, seed);

        campus::Service service(database);

        httplib::Server server;

        server.new_task_queue = [] { return new httplib::ThreadPool(8); };

        server.set_payload_max_length(256 * 1024);
        server.set_read_timeout(10, 0);
        server.set_write_timeout(10, 0);

        auto handler = [&](const httplib::Request &req, httplib::Response &res) {
            res.set_header("Cache-Control", "no-store");
            res.set_header("X-Content-Type-Options", "nosniff");

            try {
                campus::Json input = campus::Json::object();
                if (req.method == "GET") {
                    const std::set<std::string> numeric = {"store_id", "price_min", "price_max",
                                                           "on_sale",  "open",      "offset",
                                                           "area_id",  "fee_min",   "fee_max"};
                    for (const auto &parameter : req.params) {
                        campus::require(!input.contains(parameter.first), 400,
                                        "DUPLICATE_PARAMETER", "Duplicate query parameter");
                        if (numeric.count(parameter.first)) {
                            campus::require(
                                std::regex_match(parameter.second, std::regex("[0-9]{1,10}")), 400,
                                "INVALID_PARAMETER", "Integer query parameter required");
                            input[parameter.first] = std::stoll(parameter.second);
                        } else
                            input[parameter.first] = parameter.second;
                    }
                } else if (!req.body.empty())
                    input = campus::Json::parse(req.body);

                std::string bearer = req.get_header_value("Authorization"), token;

                if (bearer.rfind("Bearer ", 0) == 0)
                    token = bearer.substr(7);
                auto result = service.request(req.method, req.path, token,
                                              req.get_header_value("Idempotency-Key"), input);
                res.set_content(campus::Json({{"data", result}}).dump(),
                                "application/json; charset=utf-8");
            } catch (const campus::Error &e) {
                res.status = e.status;
                res.set_content(
                    campus::Json({{"error", {{"code", e.code}, {"message", e.what()}}}}).dump(),
                    "application/json; charset=utf-8");
            } catch (const campus::Json::exception &) {
                res.status = 400;
                res.set_content(
                    R"({"error":{"code":"INVALID_JSON","message":"Invalid JSON or field type"}})",
                    "application/json");
            } catch (const std::exception &e) {
                std::cerr << "Request failed: " << e.what() << '\n';
                res.status = 500;
                res.set_content(
                    R"({"error":{"code":"INTERNAL_ERROR","message":"Internal server error"}})",
                    "application/json");
            }
        };

        server.Get("/api/.*|/health", handler);
        server.Post("/.*", handler);
        // Serve only the explicitly selected build directory, never the repository or database.
        if (!staticRoot.empty() && !server.set_mount_point("/", staticRoot))
            throw std::runtime_error("Static build directory unavailable; build frontend first");
        if (!server.bind_to_port("127.0.0.1", port))
            throw std::runtime_error("Cannot bind to requested port");

        std::signal(SIGINT, signalHandler);
        std::signal(SIGTERM, signalHandler);
        std::atomic<bool> listening{true};
        std::thread listener([&] {
            server.listen_after_bind();
            listening = false;
        });

        std::cout << "Campus delivery API: http://127.0.0.1:" << port << "\nDatabase: " << database
                  << std::endl;

        if (seed)
            std::cout
                << "Demo mode: see README for demo accounts. Do not expose this instance publicly.\n";
        int ticks = 0;
        while (!stopping && listening) {
            if (ticks++ % 300 == 0) {
                try {
                    service.maintenance();
                } catch (const std::exception &e) {
                    std::cerr << "Maintenance failed: " << e.what() << '\n';
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        server.stop();
        listener.join();
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

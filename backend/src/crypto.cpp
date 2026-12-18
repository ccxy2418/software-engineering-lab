#include "crypto.hpp"
#include <chrono>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#endif

namespace campus {
std::string hex(const unsigned char *bytes, size_t n) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string result;
    result.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        result += digits[bytes[i] >> 4];
        result += digits[bytes[i] & 15];
    }
    return result;
}

std::string randomToken() {
    unsigned char bytes[32];
#ifdef _WIN32
    if (BCryptGenRandom(nullptr, bytes, sizeof(bytes), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0)
        throw std::runtime_error("Secure random generation failed");
#else
    if (RAND_bytes(bytes, static_cast<int>(sizeof(bytes))) != 1)
        throw std::runtime_error("Secure random generation failed");
#endif
    return hex(bytes, sizeof(bytes));
}

std::string passwordHash(const std::string &password, const std::string &salt) {
    unsigned char digest[32];
#ifdef _WIN32
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr,
                                    BCRYPT_ALG_HANDLE_HMAC_FLAG) < 0)
        throw std::runtime_error("Password algorithm unavailable");
    auto result = BCryptDeriveKeyPBKDF2(
        algorithm, reinterpret_cast<PUCHAR>(const_cast<char *>(password.data())),
        static_cast<ULONG>(password.size()),
        reinterpret_cast<PUCHAR>(const_cast<char *>(salt.data())), static_cast<ULONG>(salt.size()),
        600000, digest, sizeof(digest), 0);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (result < 0)
        throw std::runtime_error("Password hashing failed");
#else
    if (PKCS5_PBKDF2_HMAC(password.data(), static_cast<int>(password.size()),
                          reinterpret_cast<const unsigned char *>(salt.data()),
                          static_cast<int>(salt.size()), 600000, EVP_sha256(),
                          static_cast<int>(sizeof(digest)), digest) != 1)
        throw std::runtime_error("Password hashing failed");
#endif
    return hex(digest, sizeof(digest));
}

std::string sha256(const std::string &value) {
    unsigned char digest[32];
#ifdef _WIN32
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        throw std::runtime_error("SHA256 unavailable");
    auto result = BCryptHash(algorithm, nullptr, 0,
                             reinterpret_cast<PUCHAR>(const_cast<char *>(value.data())),
                             static_cast<ULONG>(value.size()), digest, sizeof(digest));
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (result < 0)
        throw std::runtime_error("SHA256 failed");
#else
    SHA256(reinterpret_cast<const unsigned char *>(value.data()), value.size(), digest);
#endif
    return hex(digest, sizeof(digest));
}

bool constantEqual(const std::string &a, const std::string &b) {
    if (a.size() != b.size())
        return false;
    unsigned char difference = 0;
    for (size_t i = 0; i < a.size(); ++i)
        difference |= static_cast<unsigned char>(a[i]) ^ static_cast<unsigned char>(b[i]);
    return difference == 0;
}

long long unixTime() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}
} // namespace campus

cmake_minimum_required(VERSION 3.20)
project(campus_delivery VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)
if(WIN32)
  add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
else()
  find_package(OpenSSL REQUIRED)
endif()

add_library(sqlite STATIC vendor/sqlite-amalgamation-3490100/sqlite3.c)
target_include_directories(sqlite PUBLIC vendor/sqlite-amalgamation-3490100)

add_library(campus_core
  src/crypto.cpp
  src/db.cpp
  src/validator.cpp
  src/order_ops.cpp
  src/service.cpp
)
target_include_directories(campus_core PUBLIC src vendor)
if(WIN32)
  target_link_libraries(campus_core PUBLIC sqlite bcrypt Threads::Threads)
else()
  target_link_libraries(campus_core PUBLIC sqlite OpenSSL::Crypto Threads::Threads)
endif()

if(MSVC)
  target_compile_options(campus_core PUBLIC /utf-8 /W4)
else()
  target_compile_options(campus_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(campus_server src/main.cpp)
if(WIN32)
  target_link_libraries(campus_server PRIVATE campus_core ws2_32 crypt32 shell32)
else()
  target_link_libraries(campus_server PRIVATE campus_core)
endif()

add_library(gtest_bundled STATIC
  vendor/googletest/src/gtest-all.cc
  vendor/googletest/src/gtest_main.cc
)
target_include_directories(gtest_bundled PUBLIC vendor/googletest/include PRIVATE vendor/googletest)
target_link_libraries(gtest_bundled PUBLIC Threads::Threads)

add_executable(campus_tests tests/service_test.cpp)
target_link_libraries(campus_tests PRIVATE campus_core)

add_executable(campus_unit_tests tests/unit_gtest.cpp)
target_link_libraries(campus_unit_tests PRIVATE campus_core gtest_bundled)

add_executable(campus_integration_tests tests/integration_gtest.cpp)
target_link_libraries(campus_integration_tests PRIVATE campus_core gtest_bundled)

enable_testing()
add_test(NAME unit_validator_gtest COMMAND campus_unit_tests)
add_test(NAME integration_five_modules_gtest COMMAND campus_integration_tests)
add_test(NAME business_e2e_regression COMMAND campus_tests)

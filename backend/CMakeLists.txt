cmake_minimum_required(VERSION 3.20)
project(BookstoreManagementSystemBackend)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 1. Force CMake to satisfy Crow's 'find_dependency(asio)' requirement
# vcpkg often creates paths dynamically; making it explicit before loading Crow prevents the crash.
find_package(asio CONFIG REQUIRED)

# 2. Locate the remaining packages compiled via the vcpkg toolchain
find_package(Crow CONFIG REQUIRED)
find_package(unofficial-libmariadb CONFIG REQUIRED)
find_package(unofficial-sodium CONFIG REQUIRED)

# 3. Declare the binary executable workspace target
add_executable(bookstore_backend src/main.cpp)

# 4. Link the targets
target_link_libraries(bookstore_backend PRIVATE
    asio
    Crow::Crow
    unofficial::libmariadb
    unofficial-sodium::sodium
)

# 5. Link required Windows network sockets package
if(WIN32)
    target_link_libraries(bookstore_backend PRIVATE ws2_32 mswsock)
endif()
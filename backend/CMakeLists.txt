cmake_minimum_required(VERSION 3.20)
project(LibraryManagementSystemBackend)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 1. Locate the packages compiled via the vcpkg toolchain
find_package(Crow CONFIG REQUIRED)
find_package(unofficial-libmariadb CONFIG REQUIRED)
find_package(unofficial-sodium CONFIG REQUIRED)

# 2. Declare the binary executable workspace target
add_executable(library_backend src/main.cpp)

# 3. Explicitly link the Crow framework target
target_link_libraries(library_backend PRIVATE
    Crow::Crow
    unofficial::libmariadb
    unofficial-sodium::sodium
)

# 4. Bind the libmariadb paths manually using the strict imported target
target_include_directories(library_backend PRIVATE ${UNOFFICIAL_LIBMARIADB_INCLUDE_DIRS})
target_link_libraries(library_backend PRIVATE unofficial::libmariadb)

# 5. Link required Windows network sockets package
if(WIN32)
    target_link_libraries(library_backend PRIVATE ws2_32 mswsock)
endif()
cmake_minimum_required(VERSION 3.20)
project(LibraryManagementSystemBackend)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 1. Locate the package installed via vcpkg
find_package(Crow CONFIG REQUIRED)

# 2. Declare the binary executable
add_executable(library_backend src/main.cpp)

# 3. Explicitly link Crow targets and its header include directories
target_link_libraries(library_backend PRIVATE Crow::Crow)

# 4. Link the required Windows sockets (our previous fix)
if(WIN32)
    target_link_libraries(library_backend PRIVATE ws2_32 mswsock)
endif()
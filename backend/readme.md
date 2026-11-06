# Bookstore Management System Backend

# Prerequisites
- **Compiler:** GCC/MinGW-w64 (via MSYS2 UCRT64)
- **Build System:** CMake (>= 3.20) and Ninja
- **Package Manager:** vcpkg
- **Database:** MySQL Server

# Initial Dependency Setup
Ensure the following packages are installed through vcpkg using the MinGW triplet:

POWERSHELL:
vcpkg install asio crow unofficial-libmariadb unofficial-sodium --triplet x64-mingw-dynamic


# Configure and Build
From the `backend` directory, run the following commands in PowerShell.

# 1. Create the build directory
mkdir build
cd build

# 2. Configure the project
Replace 'PATH_TO_VCPKG' with the path to your vcpkg installation.

cmake -S .. -B . -DCMAKE_TOOLCHAIN_FILE="PATH_TO_VCPKG/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-mingw-dynamic

# 3. Compile the executable
cmake --build . --config Release

# Running the Backend
From the `build` directory, run:

.\bookstore_backend.exe

The backend server will start and listen on the configured port.

# Environment Variables
The backend requires the following environment variable:

**Variable Description:** BOOKSTORE_DB_PASSWORD 

Set it in PowerShell before running the backend:

$env:BOOKSTORE_DB_PASSWORD = "your_database_password"
cmake_minimum_required(VERSION 3.25)

project(bank_system
  VERSION 1.0.0
  DESCRIPTION "Multi-process bank service with a custom TCP protocol"
  LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# 建置樹與安裝後的目錄配置相同（bin/ 與 lib/），兩邊都用 $ORIGIN 找到 .so。
include(GNUInstallDirs)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_INSTALL_LIBDIR "lib")
set(CMAKE_INSTALL_RPATH "$ORIGIN/../lib")

find_package(Threads REQUIRED)
include(cmake/CompilerOptions.cmake)

add_subdirectory(libs)
add_subdirectory(apps)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

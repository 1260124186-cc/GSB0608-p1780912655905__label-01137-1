cmake_minimum_required(VERSION 3.16)
project(cpp_high_concurrency_server VERSION 1.0.0 LANGUAGES CXX)

# C++17 标准
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 编译选项
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Wno-unused-parameter")
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0 -DDEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")

# 默认 Release 构建
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# 查找依赖包
find_package(Threads REQUIRED)

find_package(PkgConfig QUIET)

# SQLite3
find_path(SQLITE3_INCLUDE_DIR NAMES sqlite3.h)
find_library(SQLITE3_LIBRARY NAMES sqlite3)
if(SQLITE3_INCLUDE_DIR AND SQLITE3_LIBRARY)
    message(STATUS "Found SQLite3: ${SQLITE3_LIBRARY}")
    add_definitions(-DHAVE_SQLITE3)
else()
    message(STATUS "SQLite3 not found, SQLite backend will be disabled")
    set(SQLITE3_LIBRARY "")
endif()

# libcurl
find_path(CURL_INCLUDE_DIR NAMES curl/curl.h)
find_library(CURL_LIBRARY NAMES curl)
if(CURL_INCLUDE_DIR AND CURL_LIBRARY)
    message(STATUS "Found CURL: ${CURL_LIBRARY}")
    add_definitions(-DHAVE_CURL)
else()
    message(STATUS "libcurl not found, InfluxDB backend will use raw sockets")
    set(CURL_LIBRARY "")
endif()

# 包含目录
include_directories(${PROJECT_SOURCE_DIR}/include)
include_directories(${PROJECT_SOURCE_DIR}/src)
if(SQLITE3_INCLUDE_DIR)
    include_directories(${SQLITE3_INCLUDE_DIR})
endif()
if(CURL_INCLUDE_DIR)
    include_directories(${CURL_INCLUDE_DIR})
endif()

# 源文件
set(SOURCES
    src/main.cpp
    src/server.cpp
    src/epoll_manager.cpp
    src/thread_pool.cpp
    src/memory_pool.cpp
    src/connection.cpp
    src/http_handler.cpp
    src/stats_collector.cpp
    src/history_persister.cpp
    src/logger.cpp
)

# 可执行文件
add_executable(server ${SOURCES})

# 链接库
target_link_libraries(server
    PRIVATE
    Threads::Threads
    ${SQLITE3_LIBRARY}
    ${CURL_LIBRARY}
)

# 安装
install(TARGETS server DESTINATION bin)

# 打印构建信息
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ Standard: ${CMAKE_CXX_STANDARD}")
message(STATUS "Compiler: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")

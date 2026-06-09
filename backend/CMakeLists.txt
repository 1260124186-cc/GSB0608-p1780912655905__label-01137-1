cmake_minimum_required(VERSION 3.16)
project(cpp_high_concurrency_server VERSION 1.0.0 LANGUAGES CXX)

# C++17 标准
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 编译选项
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Wpedantic")
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0 -DDEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")

# 默认 Release 构建
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# 查找线程库
find_package(Threads REQUIRED)

# C++17 filesystem 库（GCC 需要显式链接）
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set(FILESYSTEM_LIB stdc++fs)
else()
    set(FILESYSTEM_LIB "")
endif()

# 包含目录
include_directories(${PROJECT_SOURCE_DIR}/include)
include_directories(${PROJECT_SOURCE_DIR}/src)

# 选项
option(HCS_USE_SQLITE "Enable SQLite storage backend" OFF)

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
    src/stats_storage.cpp
    src/stats_persistence.cpp
    src/csv_storage.cpp
    src/sqlite_storage.cpp
    src/influxdb_storage.cpp
    src/logger.cpp
)

# 可执行文件
add_executable(server ${SOURCES})

# 链接库
target_link_libraries(server
    PRIVATE
    Threads::Threads
    ${FILESYSTEM_LIB}
)

# SQLite 支持
if(HCS_USE_SQLITE)
    find_package(SQLite3 QUIET)
    if(SQLite3_FOUND)
        target_link_libraries(server PRIVATE SQLite::SQLite3)
    else()
        # Fallback: try pkg-config
        find_package(PkgConfig QUIET)
        if(PkgConfig_FOUND)
            pkg_check_modules(SQLITE3 REQUIRED sqlite3)
            target_include_directories(server PRIVATE ${SQLITE3_INCLUDE_DIRS})
            target_link_libraries(server PRIVATE ${SQLITE3_LIBRARIES})
        else()
            # Last fallback: try to find library directly
            find_path(SQLITE3_INCLUDE_DIR sqlite3.h)
            find_library(SQLITE3_LIBRARY NAMES sqlite3)
            if(NOT SQLITE3_INCLUDE_DIR OR NOT SQLITE3_LIBRARY)
                message(FATAL_ERROR "SQLite3 not found. Please install libsqlite3-dev.")
            endif()
            target_include_directories(server PRIVATE ${SQLITE3_INCLUDE_DIR})
            target_link_libraries(server PRIVATE ${SQLITE3_LIBRARY})
        endif()
    endif()
    target_compile_definitions(server PRIVATE HCS_USE_SQLITE)
    message(STATUS "SQLite storage backend enabled")
else()
    message(STATUS "SQLite storage backend disabled (use -DHCS_USE_SQLITE=ON to enable)")
endif()

# 安装
install(TARGETS server DESTINATION bin)

# 打印构建信息
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ Standard: ${CMAKE_CXX_STANDARD}")
message(STATUS "Compiler: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")

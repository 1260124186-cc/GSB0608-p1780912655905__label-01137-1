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

# 包含目录
include_directories(${PROJECT_SOURCE_DIR}/include)
include_directories(${PROJECT_SOURCE_DIR}/src)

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
    src/history_recorder.cpp
    src/logger.cpp
)

# 可执行文件
add_executable(server ${SOURCES})

# 链接库
target_link_libraries(server
    PRIVATE
    Threads::Threads
)

# 可选 SQLite3 支持（用于历史数据持久化）
option(HCS_ENABLE_SQLITE "Enable SQLite3 backend for HistoryRecorder" ON)
if(HCS_ENABLE_SQLITE)
    find_package(SQLite3 QUIET)
    if(SQLite3_FOUND)
        message(STATUS "SQLite3 found: ${SQLite3_VERSION} - enabling SQLite backend")
        target_compile_definitions(server PRIVATE HCS_HAVE_SQLITE3=1)
        target_include_directories(server PRIVATE ${SQLite3_INCLUDE_DIRS})
        target_link_libraries(server PRIVATE ${SQLite3_LIBRARIES})
    else()
        message(STATUS "SQLite3 not found - HistoryRecorder will only support CSV/InfluxDB")
    endif()
endif()

# 安装
install(TARGETS server DESTINATION bin)

# 打印构建信息
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ Standard: ${CMAKE_CXX_STANDARD}")
message(STATUS "Compiler: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")

cmake_minimum_required(VERSION 3.16)
project(cpp_high_concurrency_server VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Wpedantic")
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0 -DDEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Threads REQUIRED)

option(ENABLE_SQLITE "Enable SQLite3 persistence backend" ON)

if(ENABLE_SQLITE)
    find_package(SQLite3 QUIET)
    if(SQLite3_FOUND)
        message(STATUS "SQLite3 found: ${SQLite3_INCLUDE_DIRS}")
        add_definitions(-DUSE_SQLITE)
    else()
        message(STATUS "SQLite3 not found, SQLite backend will be disabled")
        set(ENABLE_SQLITE OFF)
    endif()
endif()

include_directories(${PROJECT_SOURCE_DIR}/include)
include_directories(${PROJECT_SOURCE_DIR}/src)

set(SOURCES
    src/main.cpp
    src/server.cpp
    src/epoll_manager.cpp
    src/thread_pool.cpp
    src/memory_pool.cpp
    src/connection.cpp
    src/http_handler.cpp
    src/stats_collector.cpp
    src/stats_persistence.cpp
    src/logger.cpp
)

add_executable(server ${SOURCES})

target_link_libraries(server
    PRIVATE
    Threads::Threads
)

if(ENABLE_SQLITE AND SQLite3_FOUND)
    target_link_libraries(server PRIVATE SQLite::SQLite3)
endif()

install(TARGETS server DESTINATION bin)

message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ Standard: ${CMAKE_CXX_STANDARD}")
message(STATUS "Compiler: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "SQLite3 backend: ${ENABLE_SQLITE}")

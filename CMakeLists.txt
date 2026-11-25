cmake_minimum_required(VERSION 3.20)
project(benno111_engene DESCRIPTION "benno111 engene" LANGUAGES C)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    enable_language(OBJC)
endif()

add_subdirectory(framework)
add_subdirectory(game)

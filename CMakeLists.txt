cmake_minimum_required(VERSION 3.20)
project(benno111_engene DESCRIPTION "benno111 engene" LANGUAGES C)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    enable_language(OBJC)
endif()

add_subdirectory(framework)
set(BENNO111_MODEL_ASSET_API "${CMAKE_CURRENT_SOURCE_DIR}/framework/model_assets.cmake")
add_subdirectory(game)

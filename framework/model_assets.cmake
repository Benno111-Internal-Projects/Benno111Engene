# Keep sidecar naming consistent between the host tool and target runtime.
if(ANDROID)
    set(BENNO111_MODEL_TARGET android)
elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(BENNO111_MODEL_TARGET ios)
elseif(WIN32)
    set(BENNO111_MODEL_TARGET windows)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(BENNO111_MODEL_TARGET linux)
endif()

function(benno111_model_assets_command result source destination)
    if(NOT BENNO111_MODEL_TARGET)
        set(${result} "" PARENT_SCOPE)
        return()
    endif()
    # Interpreter-only lookup uses the build host, including in iOS cross builds.
    find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
    set(${result}
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../tools/convert_models.py"
            --target "${BENNO111_MODEL_TARGET}" --source "${source}" --output "${destination}"
        PARENT_SCOPE)
endfunction()

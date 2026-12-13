find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare_quirc.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/quirc/lib" "${CMAKE_CURRENT_BINARY_DIR}/quirc-bounded"
    RESULT_VARIABLE QUIRC_PREPARE_RESULT)
if(NOT QUIRC_PREPARE_RESULT EQUAL 0)
    message(FATAL_ERROR "Could not prepare the bounded QR decoder sources")
endif()
add_library(quirc STATIC
    quirc/lib/decode.c
    "${CMAKE_CURRENT_BINARY_DIR}/quirc-bounded/identify.c"
    "${CMAKE_CURRENT_BINARY_DIR}/quirc-bounded/quirc.c"
    quirc/lib/version_db.c
)
set_target_properties(quirc PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(quirc PUBLIC quirc/lib)

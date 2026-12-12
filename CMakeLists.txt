cmake_minimum_required(VERSION 3.25)

project(riscsim LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)

add_library(riscsim_core STATIC
    src/core/decoder.cpp
    src/core/machine.cpp
    src/core/program_image.cpp
    src/core/word.cpp
    src/debug/debug_session.cpp
    src/debug/disassembly.cpp
)
target_include_directories(riscsim_core PUBLIC include)
target_compile_features(riscsim_core PUBLIC cxx_std_20)

if(EMSCRIPTEN)
    add_executable(riscsim_wasm src/wasm/session.cpp)
    target_link_libraries(riscsim_wasm PRIVATE riscsim_core)
    target_link_options(riscsim_wasm PRIVATE
        --no-entry -lembind
        -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=worker
        -sWASM_BIGINT=1 -sFILESYSTEM=0 -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=262144
    )
    set_target_properties(riscsim_wasm PROPERTIES OUTPUT_NAME riscsim SUFFIX ".mjs")

    set(site "${CMAKE_CURRENT_BINARY_DIR}/site")
    add_custom_target(stage_site ALL
        COMMAND ${CMAKE_COMMAND} -E make_directory "${site}/samples"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/web" "${site}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:riscsim_wasm>" "$<TARGET_FILE_DIR:riscsim_wasm>/riscsim.wasm" "${site}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/samples/sum_loop.hex"
            "${CMAKE_CURRENT_SOURCE_DIR}/samples/byte_lanes.hex"
            "${CMAKE_CURRENT_SOURCE_DIR}/samples/call_return.hex"
            "${site}/samples"
        DEPENDS riscsim_wasm
        VERBATIM
    )
    return()
endif()

add_executable(riscsim src/cli/main.cpp)
target_link_libraries(riscsim PRIVATE riscsim_core)

include(CTest)
if(BUILD_TESTING)
    add_executable(riscsim_differential EXCLUDE_FROM_ALL tests/differential/native_runner.cpp)
    target_link_libraries(riscsim_differential PRIVATE riscsim_core)

    function(add_riscsim_test name source)
        add_executable(riscsim_${name} ${source})
        target_link_libraries(riscsim_${name} PRIVATE riscsim_core)
        add_test(NAME riscsim.${name} COMMAND riscsim_${name} ${ARGN})
    endfunction()

    add_riscsim_test(core_smoke tests/unit/core_smoke.cpp)
    add_riscsim_test(decoder tests/unit/decoder_tests.cpp)
    add_riscsim_test(machine tests/unit/machine_tests.cpp)
    add_riscsim_test(program_image tests/unit/program_image_tests.cpp)
    add_riscsim_test(sum_loop tests/integration/sum_loop.cpp "${CMAKE_CURRENT_SOURCE_DIR}/samples/sum_loop.hex")
    add_riscsim_test(debug_session tests/unit/debug_session_tests.cpp)
    add_test(NAME riscsim.cli_batch COMMAND ${CMAKE_COMMAND}
        "-DRISCSIM=$<TARGET_FILE:riscsim>"
        "-DSAMPLES=${CMAKE_CURRENT_SOURCE_DIR}/samples"
        "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/cli batch"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/cli_batch.cmake")
endif()

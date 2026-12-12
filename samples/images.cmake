cmake_minimum_required(VERSION 3.25)

# Check by default. Pass -DGENERATE=ON to replace the checked-in .hex images.
if(USE_RUST_LLVM)
    find_program(RUSTC NAMES rustc REQUIRED)
    execute_process(COMMAND "${RUSTC}" --version --verbose OUTPUT_VARIABLE rust_version
        OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    string(REGEX MATCH "host: ([^ \r\n]+)" host "${rust_version}")
    if(NOT host)
        message(FATAL_ERROR "Could not identify the installed Rust host toolchain")
    endif()
    set(rust_host "${CMAKE_MATCH_1}")
    execute_process(COMMAND "${RUSTC}" --print sysroot OUTPUT_VARIABLE rust_sysroot
        OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    find_program(RUST_LLD NAMES rust-lld PATHS "${rust_sysroot}/lib/rustlib/${rust_host}/bin"
        NO_DEFAULT_PATH REQUIRED)
    message(STATUS "${rust_version}")
    execute_process(COMMAND "${RUST_LLD}" -flavor gnu --version COMMAND_ERROR_IS_FATAL ANY)
    set(assembler_name "LLVM/LLD")
else()
    find_program(RISCV_AS NAMES riscv64-unknown-elf-as REQUIRED)
    find_program(RISCV_LD NAMES riscv64-unknown-elf-ld REQUIRED)
    find_program(RISCV_OBJCOPY NAMES riscv64-unknown-elf-objcopy REQUIRED)
    set(assembler_name "GNU binutils")
endif()

string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef work_id)
set(work "${CMAKE_CURRENT_LIST_DIR}/../build/sample-images/${work_id}")
file(MAKE_DIRECTORY "${work}")

set(samples sum_loop byte_lanes call_return)
foreach(sample IN LISTS samples)
    set(source "${CMAKE_CURRENT_LIST_DIR}/${sample}.S")
    set(image "${CMAKE_CURRENT_LIST_DIR}/${sample}.hex")
    if(USE_RUST_LLVM)
        # Use the installed LLVM assembler without requiring a Rust standard library for RV32I.
        file(READ "${source}" assembly)
        string(FIND "${assembly}" [=["###]=] delimiter)
        if(NOT delimiter EQUAL -1)
            message(FATAL_ERROR "Unexpected Rust raw-string delimiter in ${source}")
        endif()
        file(WRITE "${work}/${sample}.rs" [=[
#![feature(no_core, rustc_attrs)]
#![no_core]
#![allow(internal_features)]
#[rustc_builtin_macro]
macro_rules! global_asm { () => {} }
global_asm!(r###"
]=] "${assembly}" [=[
"###);
]=])
        execute_process(COMMAND "${CMAKE_COMMAND}" -E env RUSTC_BOOTSTRAP=rv32_sample_assembly
            "${RUSTC}" --crate-name rv32_sample_assembly --crate-type lib --target riscv32i-unknown-none-elf
            --emit=obj -o "${sample}.o" "${sample}.rs" WORKING_DIRECTORY "${work}" COMMAND_ERROR_IS_FATAL ANY)
        execute_process(COMMAND "${RUST_LLD}" -flavor gnu -m elf32lriscv --no-relax -Ttext=0x80000000 -e _start
            --oformat=binary -o "${sample}.bin" "${sample}.o" WORKING_DIRECTORY "${work}" COMMAND_ERROR_IS_FATAL ANY)
    else()
        execute_process(COMMAND "${RISCV_AS}" -march=rv32i -mabi=ilp32 -mno-relax -mlittle-endian
            -o "${sample}.o" "${source}" WORKING_DIRECTORY "${work}" COMMAND_ERROR_IS_FATAL ANY)
        execute_process(COMMAND "${RISCV_LD}" -m elf32lriscv --no-relax -Ttext=0x80000000 -e _start
            -o "${sample}.elf" "${sample}.o" WORKING_DIRECTORY "${work}" COMMAND_ERROR_IS_FATAL ANY)
        execute_process(COMMAND "${RISCV_OBJCOPY}" --only-section=.text -O binary "${sample}.elf" "${sample}.bin"
            WORKING_DIRECTORY "${work}" COMMAND_ERROR_IS_FATAL ANY)
    endif()

    file(READ "${work}/${sample}.bin" bytes HEX)
    string(LENGTH "${bytes}" length)
    math(EXPR remainder "${length} % 8")
    if(length LESS 8 OR length GREATER 32768 OR NOT remainder EQUAL 0)
        message(FATAL_ERROR "${sample}.S assembled to an invalid image size")
    endif()
    set(words "")
    math(EXPR last_word "${length} - 8")
    foreach(offset RANGE 0 ${last_word} 8)
        string(SUBSTRING "${bytes}" ${offset} 8 word)
        string(REGEX REPLACE "(..)(..)(..)(..)" "\\4\\3\\2\\1" word "${word}")
        string(APPEND words "${word}\n")
    endforeach()

    if(GENERATE)
        file(WRITE "${work}/${sample}.hex" "${words}")
    else()
        file(STRINGS "${image}" lines)
        set(checked_in "")
        foreach(line IN LISTS lines)
            string(REGEX REPLACE "#.*$" "" word "${line}")
            string(STRIP "${word}" word)
            if(NOT word STREQUAL "")
                string(REGEX REPLACE "^0[xX]" "" word "${word}")
                string(TOLOWER "${word}" word)
                string(APPEND checked_in "${word}\n")
            endif()
        endforeach()
        if(NOT checked_in STREQUAL words)
            message(FATAL_ERROR "${sample}.hex differs from ${sample}.S. Rebuild with -DGENERATE=ON")
        endif()
        math(EXPR byte_count "${length} / 2")
        message(STATUS "Verified ${sample}.hex with ${assembler_name} (${byte_count} bytes)")
    endif()
endforeach()

if(GENERATE)
    foreach(sample IN LISTS samples)
        file(COPY_FILE "${work}/${sample}.hex" "${CMAKE_CURRENT_LIST_DIR}/${sample}.hex" ONLY_IF_DIFFERENT)
        message(STATUS "Generated ${sample}.hex")
    endforeach()
endif()

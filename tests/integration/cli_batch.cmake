cmake_minimum_required(VERSION 3.25)

function(require_text actual expected)
    string(FIND "${actual}" "${expected}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "Missing expected text '${expected}' in:\n${actual}")
    endif()
endfunction()

function(run_batch name expected_status commands)
    set(input "${WORK}/${name}.txt")
    file(WRITE "${input}" "${commands}")
    execute_process(COMMAND "${RISCSIM}" --batch ${ARGN}
        WORKING_DIRECTORY "${WORK}" INPUT_FILE "${input}" TIMEOUT 15
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors)
    string(REPLACE "\r\n" "\n" output "${output}")
    string(REPLACE "\r\n" "\n" errors "${errors}")
    if(NOT "${status}" STREQUAL "${expected_status}")
        message(FATAL_ERROR "${name} exited '${status}', expected '${expected_status}'\n${output}\n${errors}")
    endif()
    if(output MATCHES "riscsim> " OR errors MATCHES "riscsim> ")
        message(FATAL_ERROR "${name} printed an interactive prompt in batch mode")
    endif()
    if(NOT expected_status EQUAL 2 AND NOT errors STREQUAL "")
        message(FATAL_ERROR "${name} printed unexpected command errors\n${errors}")
    endif()
    set(output "${output}" PARENT_SCOPE)
    set(errors "${errors}" PARENT_SCOPE)
endfunction()

function(require_registers output)
    foreach(register RANGE 0 31)
        set(value "00000000")
        foreach(entry IN LISTS ARGN)
            if(entry MATCHES "^${register}=([0-9a-f]+)$")
                set(value "${CMAKE_MATCH_1}")
            endif()
        endforeach()
        require_text("${output}" "x${register}=0x${value}\n")
    endforeach()
endfunction()

file(MAKE_DIRECTORY "${WORK}")
file(COPY_FILE "${SAMPLES}/sum_loop.hex" "${WORK}/sum loop.HEX")
file(WRITE "${WORK}/loop.hex" "0000006f\n")
file(WRITE "${WORK}/fault.hex" "00002003\n")
file(WRITE "${WORK}/bad image.hex" "00100073\nbad word\n")
string(REPEAT "0" 262145 oversized_source)
file(WRITE "${WORK}/oversized.hex" "${oversized_source}")
string(ASCII 147 128 240 255 binary_word) # addi x1, x1, -1
file(WRITE "${WORK}/one word.bin" "${binary_word}")

execute_process(COMMAND "${RISCSIM}" --help TIMEOUT 15 RESULT_VARIABLE help_status
    OUTPUT_VARIABLE help_output ERROR_VARIABLE help_errors)
if(NOT help_status EQUAL 0 OR NOT help_errors STREQUAL "")
    message(FATAL_ERROR "CLI --help failed: ${help_errors}")
endif()
require_text("${help_output}" "Usage: riscsim [--batch] [program.hex|program.bin]")
require_text("${help_output}" "break add <addr> | break remove <addr> | break list")

run_batch(sum_loop 0 [=[
load "sum loop.HEX"
help disasm
disasm
run
regs
pc
mem 0x80004000 8
quit
invalid ignored after quit
]=])
require_text("${output}" "Loaded 32 bytes from \"sum loop.HEX\"")
require_text("${output}" "Usage: disasm [addr] [count]")
require_text("${output}" "> 0x80000000  0x00a00093  addi x1, x0, 10")
require_text("${output}" "0x80000010  0xfe009ce3  bne x1, x0, 0x80000008")
require_text("${output}" "0x80000014  0x800042b7  lui x5, 0x80004")
require_text("${output}" "0x80000018  0x00a2a023  sw x10, 0(x5)")
require_text("${output}" "Halted (EBREAK) pc=0x8000001c retired=34")
require_registers("${output}" "5=80004000" "10=00000037")
require_text("${output}" "0x80004000: 37 00 00 00 00 00 00 00")

run_batch(byte_lanes 0 "run\nregs\nmem 0x80004000 8\ndisasm 0x8000000c 64\n" "${SAMPLES}/byte_lanes.hex")
require_text("${output}" "Halted (EBREAK) pc=0x80000024 retired=9")
require_registers("${output}" "5=80004000" "6=80ff7f01" "10=ffffffff" "11=000000ff" "12=ffff80ff"
    "13=000080ff" "14=80ff7f01")
require_text("${output}" "0x80004000: 01 7f ff 80 00 00 00 00")
require_text("${output}" "0x80000010  0x00228503  lb x10, 2(x5)")
require_text("${output}" "> 0x80000024  0x00100073  ebreak")

run_batch(call_return 0 [=[
break add 0x8000000c
run
regs x1
regs x10
run
regs
disasm 2147483648 5
mem 0x80004000 4
]=] "${SAMPLES}/call_return.hex")
require_text("${output}" "Breakpoint pc=0x8000000c retired=2\nx1=0x80000008\nx10=0x00000028\n")
require_text("${output}" "Halted (EBREAK) pc=0x80000008 retired=4")
require_registers("${output}" "1=80000008" "10=0000002a")
require_text("${output}" "0x80000004  0x008000ef  jal x1, 0x8000000c")
require_text("${output}" "0x80000010  0x00008067  jalr x0, 0(x1)")
require_text("${output}" "0x80004000: 00 00 00 00")

run_batch(breakpoints 0 [=[
load "sum loop.HEX"
break add 0x8000001c
break add 0x80000000
break add 0x80000000
break remove 0x80000004
break list
run
step
run
run
reset
run
load loop.hex
break list
break add 0x80000000
run 4
run 4
step
run 4
break remove 0x80000000
run
quit
]=])
require_text("${output}" "Breakpoint already set at 0x80000000")
require_text("${output}" "No breakpoint at 0x80000004\n0x80000000\n0x8000001c\n")
require_text("${output}" "Breakpoint pc=0x80000000 retired=0\nStepped 0x80000000 pc=0x80000004 retired=1\n")
require_text("${output}" "Breakpoint pc=0x8000001c retired=34\nHalted (EBREAK) pc=0x8000001c retired=34\n")
require_text("${output}" "Reset pc=0x80000000 retired=0\nBreakpoint pc=0x80000000 retired=0\n")
require_text("${output}" "Loaded 4 bytes from \"loop.hex\"\nNo breakpoints\n")
require_text("${output}" "Breakpoint pc=0x80000000 retired=0\nBreakpoint pc=0x80000000 retired=1\n")
require_text("${output}" "Stepped 0x80000000 pc=0x80000000 retired=2\nBreakpoint pc=0x80000000 retired=2\n")
require_text("${output}" "Budget exhausted pc=0x80000000 retired=1000002")

run_batch(binary 0 "load 'one word.bin'\nrun 1\nregs x1\nquit\n")
require_text("${output}" "Budget exhausted pc=0x80000004 retired=1\nx1=0xffffffff")

run_batch(fault 1 "run\npc\nregs x0\ndisasm\nmem 0x80004001 2\nreset\nload \"sum loop.HEX\"\nrun\n" fault.hex)
require_text("${output}" "Fault (LoadAccessFault) pc=0x80000000 retired=0 word=0x00002003 address=0x00000000 width=4")
require_text("${output}" "pc=0x80000000 retired=0\nx0=0x00000000\n> 0x80000000  0x00002003  lw x0, 0(x0)\n")
require_text("${output}" "0x80004001: 00 00")
require_text("${output}" "Halted (EBREAK) pc=0x8000001c retired=34")

run_batch(invalid 2 [=[
step
load fault.hex
break add 0x80000000
step
step extra
run 0
run 18446744073709551616
run -1
regs x32
regs x0x1
mem 0x100000000 1
mem 0x80004000 257
mem 0x80004000 0
mem 0x8000ffff 2
disasm 0x80000000 65
disasm 0x80000001
disasm 0x80004000
break list extra
break add 0x80000002
help absent
load "unmatched
load "bad image.hex"
load absent.hex
load oversized.hex
unrecognized
break list
pc
]=])
require_text("${output}" "Fault (LoadAccessFault) pc=0x80000000 retired=0")
require_text("${output}" "0x80000000\npc=0x80000000 retired=0\n")
foreach(expected IN ITEMS "Load a program first" "Wrong number of arguments" "Run limit must be a positive 64-bit integer"
        "Expected a register name from x0 to x31" "1 to 256 bytes" "Memory range is outside mapped memory"
        "1 to 64 instructions" "Disassembly requires an aligned, loaded instruction address"
        "Expected break add, break remove, or break list" "Breakpoint requires an aligned, loaded instruction address"
        "Unknown help topic" "Invalid quoted argument" "bad image.hex\" (line 2)" "Cannot open \"absent.hex\""
        "oversized.hex\" exceeds the 262144-byte .hex file limit" "Unknown command")
    require_text("${errors}" "${expected}")
endforeach()

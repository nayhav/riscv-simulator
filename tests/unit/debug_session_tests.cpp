#include "riscsim/debug_session.hpp"
#include "riscsim/disassembly.hpp"

#include "../test_support.hpp"

namespace {

using namespace riscsim;
using test::check;

DebugResult run(DebugSession& session, std::uint64_t budget = 20)
{
    const auto started = session.begin_run(budget);
    return started.reason == DebugReason::Running ? session.run_slice(budget) : started;
}

void breakpoint_and_lifecycle()
{
    DebugSession session;
    check(session.step().reason == DebugReason::NoProgram && run(session).reason == DebugReason::NoProgram,
          "an empty debugger cannot execute");
    check(session.add_breakpoint(text_base) == BreakpointStatus::InvalidAddress, "empty debugger rejects breakpoints");
    check(!session.load_hex("00100093\n00208093\n00100073\n"), "load debugger fixture");
    check(session.add_breakpoint(text_base + 8) == BreakpointStatus::Added, "add breakpoint on EBREAK");
    check(session.add_breakpoint(text_base) == BreakpointStatus::Added, "add entry breakpoint");
    check(session.add_breakpoint(text_base) == BreakpointStatus::AlreadyPresent, "duplicate breakpoint");
    check(session.remove_breakpoint(text_base + 4) == BreakpointStatus::NotFound, "delete an absent breakpoint");
    check(session.add_breakpoint(text_base + 2) == BreakpointStatus::InvalidAddress
              && session.add_breakpoint(text_base + 12) == BreakpointStatus::InvalidAddress,
          "breakpoints require aligned loaded words");
    check(session.breakpoints() == std::vector<std::uint32_t>{text_base, text_base + 8}, "breakpoint list is sorted");

    const auto entry = run(session);
    check(entry == DebugResult{DebugReason::Breakpoint, text_base, 0, {}}, "run stops before the entry instruction");
    check(session.step() == DebugResult{DebugReason::Stepped, text_base + 4, 1,
                                        StepResult{StepStatus::Retired, text_base, 0x00100093, {}}},
          "Step bypasses breakpoint for one instruction");
    check(session.snapshot().registers[1] == 1, "Step writes the destination register");

    const auto budget = run(session, 1);
    check(budget == DebugResult{DebugReason::BudgetExhausted, text_base + 8, 2, {}}, "budget wins at the retirement boundary");
    const auto before_halt = run(session);
    check(before_halt == DebugResult{DebugReason::Breakpoint, text_base + 8, 2, {}}, "breakpoint preempts EBREAK");
    const auto halt = run(session);
    check(halt == DebugResult{DebugReason::Halted, text_base + 8, 2,
                              StepResult{StepStatus::Halted, text_base + 8, 0x00100073, {}}},
          "resumption passes the breakpoint and reports EBREAK separately");
    check(run(session) == halt && session.step() == halt, "terminal instruction takes precedence on later commands");
    check(session.snapshot().registers[1] == 3, "both arithmetic instructions completed");

    session.reset();
    check(session.last_result().reason == DebugReason::Ready && session.snapshot() == Snapshot{}
              && session.breakpoints() == std::vector<std::uint32_t>{text_base, text_base + 8} && run(session) == entry,
          "reset restores the machine and preserves breakpoints");
    const auto bad_hex = session.load_hex("00100073\nnot-hex");
    check(bad_hex && bad_hex->line == 2 && session.last_result() == entry && session.snapshot() == Snapshot{},
          "bad hex preserves the breakpoint stop and CPU state");
    check(run(session) == before_halt, "resume bypass survived the failed load");
    check(bool(session.load_binary(std::array<std::uint8_t, 1>{0x73})), "reject a partial binary");
    check(session.last_result() == before_halt && session.breakpoints().size() == 2, "bad binary preserves debugger state");
    check(!session.load_binary(std::array<std::uint8_t, 4>{0x73, 0, 0x10, 0}) && session.breakpoints().empty()
              && run(session).reason == DebugReason::Halted && session.snapshot() == Snapshot{},
          "successful load replaces the image and clears its breakpoints");
}

void run_slices_and_loop()
{
    DebugSession session;
    check(!session.load_hex("0000006f\n"), "load JAL self-loop");
    check(session.add_breakpoint(text_base) == BreakpointStatus::Added, "break on self-loop");
    check(run(session).reason == DebugReason::Breakpoint, "stop before executing loop");
    check(session.begin_run(3).reason == DebugReason::Running && session.run_slice(0).retired == 0,
          "begin_run and an empty slice leave the instruction untouched");
    check(session.pause() == DebugResult{DebugReason::Paused, text_base, 0, {}}, "pause before a resumed instruction");
    check(session.run_slice(20).reason == DebugReason::Paused, "a paused run does not execute");
    check(session.begin_run(3).reason == DebugReason::Running
              && session.run_slice(1) == DebugResult{DebugReason::Running, text_base, 1, {}},
          "resume bypass lasts exactly one self-loop instruction");
    check(session.run_slice(2) == DebugResult{DebugReason::Breakpoint, text_base, 1, {}},
          "the next slice catches the same breakpoint without retiring again");
    check(run(session) == DebugResult{DebugReason::Breakpoint, text_base, 2, {}},
          "run within one slice stops again on the self-loop");
    check(session.step().reason == DebugReason::Stepped && session.snapshot().retired == 3
              && run(session) == DebugResult{DebugReason::Breakpoint, text_base, 3, {}},
          "Step consumes the breakpoint bypass and the next run stops immediately");

    check(session.remove_breakpoint(text_base) == BreakpointStatus::Removed
              && session.add_breakpoint(text_base) == BreakpointStatus::Added
              && run(session) == DebugResult{DebugReason::Breakpoint, text_base, 3, {}},
          "recreated breakpoint stops before the same instruction");
    check(session.remove_breakpoint(text_base) == BreakpointStatus::Removed, "remove loop breakpoint");
    check(session.begin_run(3).reason == DebugReason::Running && session.run_slice(1).retired == 4, "start bounded run");
    check(bool(session.load_hex("bad")), "reject malformed load while a sliced run is active");
    check(session.begin_run(0).reason == DebugReason::InvalidBudget && session.begin_run(500).reason == DebugReason::Running,
          "invalid and repeated start requests leave the current run budget intact");
    check(session.run_slice(20) == DebugResult{DebugReason::BudgetExhausted, text_base, 6, {}},
          "total budget counts retirements across slices and survives failed loads");
    check(session.begin_run(10).reason == DebugReason::Running, "start another sliced run");
    session.reset();
    check(session.run_slice(10).reason == DebugReason::Ready && session.snapshot().retired == 0, "reset cancels the active run");
}

void inspect_and_report_fault()
{
    DebugSession session;
    check(!session.load_hex("00002003\nffffffff\n00100073\n"), "load fault fixture");
    const auto inspection = session.inspect_instructions(text_base, 64);
    const auto& rows = std::get<std::vector<InstructionAt>>(inspection);
    check(rows.size() == 3 && rows[2].address == text_base + 8, "disassembly clips at the end of loaded text");
    check(disassemble(rows[0].instruction, rows[0].address) == "lw x0, 0(x0)"
              && disassemble(rows[1].instruction, rows[1].address) == ".word 0xffffffff (unsupported)"
              && disassemble(rows[2].instruction, rows[2].address) == "ebreak", "format known and unsupported instructions");
    check(std::get<InspectionError>(session.inspect_instructions(text_base, 65)) == InspectionError::InvalidCount,
          "reject oversized disassembly");
    check(std::get<InspectionError>(session.inspect_instructions(text_base + 1, 1)) == InspectionError::InvalidAddress
              && std::get<InspectionError>(session.inspect_instructions(data_base, 1)) == InspectionError::InvalidAddress,
          "reject misaligned or nonexecutable disassembly addresses");

    const auto fault = run(session);
    check(fault == DebugResult{DebugReason::Fault, text_base, 0,
                               StepResult{StepStatus::Fault, text_base, 0x00002003, Fault{FaultCause::LoadAccessFault, 0u, 4u}}},
          "fault keeps the attempted word, address and width in the debugger result");
    check(std::get<std::vector<std::uint8_t>>(session.inspect_memory(text_base + 1, 3)) == std::vector<std::uint8_t>{0x20, 0, 0},
          "inspect unaligned memory after a guest fault");
    check(std::get<std::vector<std::uint8_t>>(session.inspect_memory(memory_end - 256, 256)).size() == 256,
          "can inspect exactly 256 bytes through the last mapped byte");
    check(std::get<InspectionError>(session.inspect_memory(memory_end - 1, 2)) == InspectionError::InvalidAddress
              && std::get<InspectionError>(session.inspect_memory(text_base, 0)) == InspectionError::InvalidCount
              && std::get<InspectionError>(session.inspect_memory(text_base, 257)) == InspectionError::InvalidCount,
          "memory checks count and full mapped range");
    check(session.snapshot() == Snapshot{} && session.last_result() == fault && run(session) == fault,
          "inspection and Run preserve the latched guest fault");
}

} // namespace

int main()
{
    breakpoint_and_lifecycle();
    run_slices_and_loop();
    inspect_and_report_fault();
}

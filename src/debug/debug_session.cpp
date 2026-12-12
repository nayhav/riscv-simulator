#include "riscsim/debug_session.hpp"

namespace riscsim {

void DebugSession::load(const ProgramImage& image) noexcept
{
    machine_.load(image);
    image_loaded();
}

std::optional<ImageError> DebugSession::load_hex(std::string_view source) noexcept
{
    if (const auto error = machine_.load_hex(source)) {
        return error;
    }
    image_loaded();
    return std::nullopt;
}

std::optional<ImageError> DebugSession::load_binary(std::span<const std::uint8_t> source) noexcept
{
    if (const auto error = machine_.load_binary(source)) {
        return error;
    }
    image_loaded();
    return std::nullopt;
}

void DebugSession::image_loaded() noexcept
{
    breakpoints_.clear();
    resume_from_.reset();
    record(DebugReason::Ready);
}

void DebugSession::reset() noexcept
{
    machine_.reset();
    resume_from_.reset();
    record(program_size() == 0 ? DebugReason::NoProgram : DebugReason::Ready);
}

DebugResult DebugSession::record(DebugReason reason, std::optional<StepResult> instruction) noexcept
{
    if (reason != DebugReason::Running) {
        remaining_ = 0;
    }
    const auto state = snapshot();
    last_ = {reason, state.pc, state.retired, instruction};
    return last_;
}

DebugResult DebugSession::record_step(const StepResult& step) noexcept
{
    switch (step.status) {
    case StepStatus::NoProgram: return record(DebugReason::NoProgram);
    case StepStatus::Retired: return record(DebugReason::Stepped, step);
    case StepStatus::Halted: return record(DebugReason::Halted, step);
    case StepStatus::Fault: return record(DebugReason::Fault, step);
    }
    return record(DebugReason::NoProgram);
}

DebugResult DebugSession::step() noexcept
{
    resume_from_.reset();
    return record_step(machine_.step());
}

DebugResult DebugSession::begin_run(std::uint64_t budget) noexcept
{
    if (budget == 0) {
        const auto state = snapshot();
        return {DebugReason::InvalidBudget, state.pc, state.retired, {}};
    }
    if (remaining_ != 0) {
        return last_;
    }
    if (const auto terminal = machine_.terminal_result()) {
        return record_step(*terminal);
    }
    if (program_size() == 0) {
        return record(DebugReason::NoProgram);
    }

    remaining_ = budget;
    return record(DebugReason::Running);
}

DebugResult DebugSession::run_slice(std::uint64_t max_instructions) noexcept
{
    if (remaining_ == 0 || max_instructions == 0) {
        return last_;
    }
    for (std::uint64_t attempt = 0; attempt < max_instructions; ++attempt) {
        if (!breakpoints_.empty()) {
            const auto pc = snapshot().pc;
            if (breakpoints_.contains(pc) && resume_from_ != pc) {
                resume_from_ = pc;
                return record(DebugReason::Breakpoint);
            }
        }
        // Consume the bypass on the instruction attempt, including an attempt that halts or faults.
        resume_from_.reset();
        const auto result = machine_.step();
        if (result.status != StepStatus::Retired) {
            return record_step(result);
        }
        if (--remaining_ == 0) {
            return record(DebugReason::BudgetExhausted);
        }
    }
    return record(DebugReason::Running);
}

DebugResult DebugSession::pause() noexcept
{
    return remaining_ == 0 ? last_ : record(DebugReason::Paused);
}

DebugResult DebugSession::last_result() const noexcept { return last_; }
Snapshot DebugSession::snapshot() const noexcept { return machine_.snapshot(); }
std::size_t DebugSession::program_size() const noexcept { return machine_.program_size(); }

BreakpointStatus DebugSession::add_breakpoint(std::uint32_t address)
{
    if (!machine_.inspect_instruction(address)) {
        return BreakpointStatus::InvalidAddress;
    }
    return breakpoints_.insert(address).second ? BreakpointStatus::Added : BreakpointStatus::AlreadyPresent;
}

BreakpointStatus DebugSession::remove_breakpoint(std::uint32_t address) noexcept
{
    if (!machine_.inspect_instruction(address)) {
        return BreakpointStatus::InvalidAddress;
    }
    if (breakpoints_.erase(address) == 0) {
        return BreakpointStatus::NotFound;
    }
    if (resume_from_ == address) {
        resume_from_.reset();
    }
    return BreakpointStatus::Removed;
}

std::vector<std::uint32_t> DebugSession::breakpoints() const
{
    return {breakpoints_.begin(), breakpoints_.end()};
}

MemoryInspection DebugSession::inspect_memory(std::uint32_t address, std::size_t count) const
{
    if (count == 0 || count > max_memory_inspection) {
        return InspectionError::InvalidCount;
    }
    std::vector<std::uint8_t> bytes(count);
    if (!machine_.read_memory(address, bytes)) {
        return InspectionError::InvalidAddress;
    }
    return bytes;
}

InstructionInspection DebugSession::inspect_instructions(std::uint32_t address, std::size_t count) const
{
    if (count == 0 || count > max_disassembly_inspection) {
        return InspectionError::InvalidCount;
    }
    std::vector<InstructionAt> instructions;
    for (std::size_t index = 0; index < count; ++index, address += 4u) {
        const auto instruction = machine_.inspect_instruction(address);
        if (!instruction) {
            break;
        }
        instructions.push_back({address, *instruction});
    }
    if (instructions.empty()) {
        return InspectionError::InvalidAddress;
    }
    return instructions;
}

} // namespace riscsim

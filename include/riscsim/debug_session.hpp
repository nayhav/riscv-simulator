#ifndef RISCSIM_DEBUG_SESSION_HPP
#define RISCSIM_DEBUG_SESSION_HPP

#include "riscsim/machine.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <variant>
#include <vector>

namespace riscsim {

inline constexpr std::uint64_t default_run_budget = 1'000'000;
inline constexpr std::size_t max_memory_inspection = 256;
inline constexpr std::size_t max_disassembly_inspection = 64;

enum class DebugReason {
    NoProgram, Ready, Stepped, Running, Breakpoint, Halted, Fault, BudgetExhausted, Paused, InvalidBudget,
};

struct DebugResult {
    DebugReason reason;
    std::uint32_t pc;
    std::uint64_t retired;
    std::optional<StepResult> instruction;

    bool operator==(const DebugResult&) const = default;
};

enum class BreakpointStatus { Added, AlreadyPresent, Removed, NotFound, InvalidAddress };
enum class InspectionError { InvalidCount, InvalidAddress };

struct InstructionAt {
    std::uint32_t address;
    InstructionView instruction;
};

using MemoryInspection = std::variant<std::vector<std::uint8_t>, InspectionError>;
using InstructionInspection = std::variant<std::vector<InstructionAt>, InspectionError>;

class DebugSession {
public:
    void load(const ProgramImage& image) noexcept;
    [[nodiscard]] std::optional<ImageError> load_hex(std::string_view source) noexcept;
    [[nodiscard]] std::optional<ImageError> load_binary(std::span<const std::uint8_t> source) noexcept;
    void reset() noexcept;

    [[nodiscard]] DebugResult step() noexcept;
    [[nodiscard]] DebugResult begin_run(std::uint64_t budget = default_run_budget) noexcept;
    [[nodiscard]] DebugResult run_slice(std::uint64_t max_instructions) noexcept;
    [[nodiscard]] DebugResult pause() noexcept;
    [[nodiscard]] DebugResult last_result() const noexcept;

    [[nodiscard]] BreakpointStatus add_breakpoint(std::uint32_t address);
    [[nodiscard]] BreakpointStatus remove_breakpoint(std::uint32_t address) noexcept;
    [[nodiscard]] std::vector<std::uint32_t> breakpoints() const;

    [[nodiscard]] Snapshot snapshot() const noexcept;
    [[nodiscard]] std::size_t program_size() const noexcept;
    [[nodiscard]] MemoryInspection inspect_memory(std::uint32_t address, std::size_t count) const;
    [[nodiscard]] InstructionInspection inspect_instructions(std::uint32_t address, std::size_t count) const;

private:
    void image_loaded() noexcept;
    DebugResult record(DebugReason reason, std::optional<StepResult> instruction = {}) noexcept;
    DebugResult record_step(const StepResult& step) noexcept;

    Machine machine_;
    std::set<std::uint32_t> breakpoints_;
    std::optional<std::uint32_t> resume_from_;
    std::uint64_t remaining_{};
    DebugResult last_{DebugReason::NoProgram, text_base, 0, {}};
};

} // namespace riscsim

#endif

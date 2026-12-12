#ifndef RISCSIM_MACHINE_HPP
#define RISCSIM_MACHINE_HPP

#include "riscsim/decoder.hpp"
#include "riscsim/program_image.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace riscsim {

enum class StepStatus { NoProgram, Retired, Halted, Fault };

enum class FaultCause {
    IllegalInstruction,
    InstructionAddressMisaligned,
    InstructionAccessFault,
    LoadAddressMisaligned,
    LoadAccessFault,
    StoreAddressMisaligned,
    StoreAccessFault,
};

struct Fault {
    FaultCause cause;
    std::optional<std::uint32_t> address;
    std::optional<unsigned> width;

    bool operator==(const Fault&) const = default;
};

struct StepResult {
    StepStatus status;
    std::uint32_t pc; // The PC before this step.
    std::optional<std::uint32_t> word;
    std::optional<Fault> fault;

    bool operator==(const StepResult&) const = default;
};

struct Snapshot {
    std::array<std::uint32_t, 32> registers{};
    std::uint32_t pc{text_base};
    std::uint64_t retired{};

    bool operator==(const Snapshot&) const = default;
};

struct InstructionView {
    std::uint32_t word;
    std::optional<DecodedInstruction> decoded;
};

class Machine {
public:
    void load(const ProgramImage& image) noexcept;
    [[nodiscard]] std::optional<ImageError> load_hex(std::string_view source) noexcept;
    [[nodiscard]] std::optional<ImageError> load_binary(std::span<const std::uint8_t> source) noexcept;
    void reset() noexcept;

    [[nodiscard]] StepResult step() noexcept;
    [[nodiscard]] Snapshot snapshot() const noexcept;
    [[nodiscard]] std::size_t program_size() const noexcept;
    [[nodiscard]] std::optional<StepResult> terminal_result() const noexcept;

    [[nodiscard]] std::optional<InstructionView> inspect_instruction(std::uint32_t address) const noexcept;
    // On failure, destination is left untouched. Inspections can read unaligned byte ranges.
    [[nodiscard]] bool read_memory(std::uint32_t address, std::span<std::uint8_t> destination) const noexcept;

private:
    [[nodiscard]] std::optional<ImageError> load_parsed(const ImageResult& parsed) noexcept;
    StepResult stop(StepResult result) noexcept;

    std::array<std::uint8_t, text_capacity + data_capacity> memory_{};
    std::size_t program_size_{};
    Snapshot state_;
    std::optional<StepResult> terminal_;
};

} // namespace riscsim

#endif

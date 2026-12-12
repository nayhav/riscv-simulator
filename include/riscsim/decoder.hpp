#ifndef RISCSIM_DECODER_HPP
#define RISCSIM_DECODER_HPP

#include <cstdint>
#include <optional>

namespace riscsim {

enum class Operation {
    Add, Sub, Sll, Slt, Sltu, Xor, Srl, Sra, Or, And,
    Addi, Slti, Sltiu, Xori, Ori, Andi, Slli, Srli, Srai,
    Lui, Auipc,
    Lb, Lh, Lw, Lbu, Lhu,
    Sb, Sh, Sw,
    Beq, Bne, Blt, Bge, Bltu, Bgeu,
    Jal, Jalr,
    Ebreak,
};

enum class InstructionFormat { R, I, S, B, U, J };

struct DecodedInstruction {
    Operation operation;
    InstructionFormat format;
    std::uint8_t rd{};
    std::uint8_t rs1{};
    std::uint8_t rs2{};
    std::uint32_t immediate{}; // RV32 bit pattern, including sign extension or scaling.

    bool operator==(const DecodedInstruction&) const = default;
};

[[nodiscard]] std::optional<DecodedInstruction> decode(std::uint32_t word) noexcept;

} // namespace riscsim

#endif

#include "riscsim/decoder.hpp"

#include "bits.hpp"

#include <array>

namespace riscsim {
namespace {

using Op = Operation;
using Format = InstructionFormat;

constexpr std::array register_ops{Op::Add, Op::Sll, Op::Slt, Op::Sltu, Op::Xor, Op::Srl, Op::Or, Op::And};
constexpr std::array immediate_ops{Op::Addi, Op::Slli, Op::Slti, Op::Sltiu, Op::Xori, Op::Srli, Op::Ori, Op::Andi};
constexpr std::array<std::optional<Op>, 8> load_ops{
    Op::Lb, Op::Lh, Op::Lw, std::nullopt, Op::Lbu, Op::Lhu, std::nullopt, std::nullopt,
};
constexpr std::array store_ops{Op::Sb, Op::Sh, Op::Sw};
constexpr std::array<std::optional<Op>, 8> branch_ops{
    Op::Beq, Op::Bne, std::nullopt, std::nullopt, Op::Blt, Op::Bge, Op::Bltu, Op::Bgeu,
};

constexpr std::uint32_t branch_immediate(std::uint32_t word) noexcept
{
    const auto bits = ((word >> 31) << 12)
        | (((word >> 7) & 1u) << 11)
        | (((word >> 25) & 0x3fu) << 5)
        | (((word >> 8) & 0x0fu) << 1);
    return detail::sign_extend(bits, 13);
}

constexpr std::uint32_t jump_immediate(std::uint32_t word) noexcept
{
    const auto bits = ((word >> 31) << 20)
        | (word & 0x000ff000u)
        | (((word >> 20) & 1u) << 11)
        | (((word >> 21) & 0x3ffu) << 1);
    return detail::sign_extend(bits, 21);
}

} // namespace

std::optional<DecodedInstruction> decode(std::uint32_t word) noexcept
{
    const auto rd = static_cast<std::uint8_t>((word >> 7) & 31u);
    const auto rs1 = static_cast<std::uint8_t>((word >> 15) & 31u);
    const auto rs2 = static_cast<std::uint8_t>((word >> 20) & 31u);
    const auto funct3 = (word >> 12) & 7u;
    const auto funct7 = word >> 25;
    const auto i_imm = detail::sign_extend(word >> 20, 12);

    switch (word & 0x7fu) {
    case 0x33: // Register arithmetic and logic.
        if (funct7 == 0) {
            return DecodedInstruction{register_ops[funct3], Format::R, rd, rs1, rs2};
        }
        if (funct7 == 0x20 && (funct3 == 0 || funct3 == 5)) {
            return DecodedInstruction{funct3 == 0 ? Op::Sub : Op::Sra, Format::R, rd, rs1, rs2};
        }
        break;
    case 0x13: // Immediate arithmetic and logic.
        if (funct3 != 1 && funct3 != 5) {
            return DecodedInstruction{immediate_ops[funct3], Format::I, rd, rs1, 0, i_imm};
        }
        if (funct7 == 0) {
            return DecodedInstruction{immediate_ops[funct3], Format::I, rd, rs1, 0, rs2};
        }
        if (funct3 == 5 && funct7 == 0x20) {
            return DecodedInstruction{Op::Srai, Format::I, rd, rs1, 0, rs2};
        }
        break;
    case 0x37:
        return DecodedInstruction{Op::Lui, Format::U, rd, 0, 0, word & 0xfffff000u};
    case 0x17:
        return DecodedInstruction{Op::Auipc, Format::U, rd, 0, 0, word & 0xfffff000u};
    case 0x03:
        if (const auto op = load_ops[funct3]) {
            return DecodedInstruction{*op, Format::I, rd, rs1, 0, i_imm};
        }
        break;
    case 0x23:
        if (funct3 < store_ops.size()) {
            const auto immediate = detail::sign_extend((funct7 << 5) | rd, 12);
            return DecodedInstruction{store_ops[funct3], Format::S, 0, rs1, rs2, immediate};
        }
        break;
    case 0x63:
        if (const auto op = branch_ops[funct3]) {
            return DecodedInstruction{*op, Format::B, 0, rs1, rs2, branch_immediate(word)};
        }
        break;
    case 0x6f:
        return DecodedInstruction{Op::Jal, Format::J, rd, 0, 0, jump_immediate(word)};
    case 0x67:
        if (funct3 == 0) {
            return DecodedInstruction{Op::Jalr, Format::I, rd, rs1, 0, i_imm};
        }
        break;
    case 0x73:
        if (word == 0x00100073u) {
            return DecodedInstruction{Op::Ebreak, Format::I};
        }
        break;
    }
    return std::nullopt;
}

} // namespace riscsim

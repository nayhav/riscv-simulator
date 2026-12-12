#include "riscsim/disassembly.hpp"

#include <bit>
#include <format>
#include <string_view>

namespace riscsim {
namespace {

using Op = Operation;

constexpr std::string_view mnemonic(Op operation) noexcept
{
    switch (operation) {
    case Op::Add: return "add";
    case Op::Sub: return "sub";
    case Op::Sll: return "sll";
    case Op::Slt: return "slt";
    case Op::Sltu: return "sltu";
    case Op::Xor: return "xor";
    case Op::Srl: return "srl";
    case Op::Sra: return "sra";
    case Op::Or: return "or";
    case Op::And: return "and";
    case Op::Addi: return "addi";
    case Op::Slti: return "slti";
    case Op::Sltiu: return "sltiu";
    case Op::Xori: return "xori";
    case Op::Ori: return "ori";
    case Op::Andi: return "andi";
    case Op::Slli: return "slli";
    case Op::Srli: return "srli";
    case Op::Srai: return "srai";
    case Op::Lui: return "lui";
    case Op::Auipc: return "auipc";
    case Op::Lb: return "lb";
    case Op::Lh: return "lh";
    case Op::Lw: return "lw";
    case Op::Lbu: return "lbu";
    case Op::Lhu: return "lhu";
    case Op::Sb: return "sb";
    case Op::Sh: return "sh";
    case Op::Sw: return "sw";
    case Op::Beq: return "beq";
    case Op::Bne: return "bne";
    case Op::Blt: return "blt";
    case Op::Bge: return "bge";
    case Op::Bltu: return "bltu";
    case Op::Bgeu: return "bgeu";
    case Op::Jal: return "jal";
    case Op::Jalr: return "jalr";
    case Op::Ebreak: return "ebreak";
    }
    return {};
}

} // namespace

std::string disassemble(const InstructionView& instruction, std::uint32_t pc)
{
    if (!instruction.decoded) {
        return std::format(".word 0x{:08x} (unsupported)", instruction.word);
    }
    const auto& decoded = *instruction.decoded;
    const auto name = mnemonic(decoded.operation);
    const auto immediate = std::bit_cast<std::int32_t>(decoded.immediate);
    const auto rd = decoded.rd;
    const auto rs1 = decoded.rs1;
    const auto rs2 = decoded.rs2;

    switch (decoded.format) {
    case InstructionFormat::R:
        return std::format("{} x{}, x{}, x{}", name, rd, rs1, rs2);
    case InstructionFormat::I:
        switch (decoded.operation) {
        case Op::Ebreak:
            return std::string{name};
        case Op::Lb: case Op::Lh: case Op::Lw: case Op::Lbu: case Op::Lhu: case Op::Jalr:
            return std::format("{} x{}, {}(x{})", name, rd, immediate, rs1);
        default:
            return std::format("{} x{}, x{}, {}", name, rd, rs1, immediate);
        }
    case InstructionFormat::S:
        return std::format("{} x{}, {}(x{})", name, rs2, immediate, rs1);
    case InstructionFormat::B:
        return std::format("{} x{}, x{}, 0x{:08x}", name, rs1, rs2, pc + decoded.immediate);
    case InstructionFormat::U:
        return std::format("{} x{}, 0x{:x}", name, rd, decoded.immediate >> 12);
    case InstructionFormat::J:
        return std::format("{} x{}, 0x{:08x}", name, rd, pc + decoded.immediate);
    }
    return std::format(".word 0x{:08x} (unsupported)", instruction.word);
}

} // namespace riscsim

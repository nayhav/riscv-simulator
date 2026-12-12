#include "riscsim/decoder.hpp"

#include "../test_support.hpp"

namespace {

using riscsim::decode;
using Op = riscsim::Operation;
using Format = riscsim::InstructionFormat;
using test::check;

void operation_identity()
{
    struct Case {
        std::uint32_t word;
        Op operation;
    };
    constexpr Case cases[]{
        {0x00628533, Op::Add}, {0x40608533, Op::Sub}, {0x00311533, Op::Sll}, {0x0020a533, Op::Slt},
        {0x0020b533, Op::Sltu}, {0x0020c533, Op::Xor}, {0x0030d533, Op::Srl}, {0x4070d533, Op::Sra},
        {0x0060e533, Op::Or}, {0x0020f533, Op::And},
        {0x00128513, Op::Addi}, {0xfff0a513, Op::Slti}, {0xfff0b513, Op::Sltiu}, {0xfff0c513, Op::Xori},
        {0x80006513, Op::Ori}, {0x7ff17513, Op::Andi}, {0x01f31513, Op::Slli}, {0x01f0d513, Op::Srli},
        {0x41f0d513, Op::Srai}, {0xdeadb537, Op::Lui}, {0x80000517, Op::Auipc},
        {0x00208183, Op::Lb}, {0x00209203, Op::Lh}, {0x0000a283, Op::Lw}, {0x0030c303, Op::Lbu},
        {0x0020d383, Op::Lhu}, {0x002080a3, Op::Sb}, {0x00209123, Op::Sh}, {0x0020a023, Op::Sw},
        {0x00308463, Op::Beq}, {0x00209463, Op::Bne}, {0x0020c463, Op::Blt}, {0x0030d463, Op::Bge},
        {0x00116463, Op::Bltu}, {0x0020f463, Op::Bgeu}, {0x008002ef, Op::Jal}, {0xffc282e7, Op::Jalr},
        {0x00100073, Op::Ebreak},
    };
    for (const auto& test_case : cases) {
        const auto decoded = decode(test_case.word);
        check(decoded && decoded->operation == test_case.operation, "exact operation tag for supported encoding");
    }
}

void operands_and_signed_boundaries()
{
    struct Case {
        std::uint32_t word;
        riscsim::DecodedInstruction expected;
    };
    constexpr Case cases[]{
        {0x40988fb3, {Op::Sub, Format::R, 31, 17, 9}},
        {0x7ff88f93, {Op::Addi, Format::I, 31, 17, 0, 2047}},
        {0x8008af93, {Op::Slti, Format::I, 31, 17, 0, 0xfffff800}},
        {0x41f8df93, {Op::Srai, Format::I, 31, 17, 0, 31}},
        {0x8008cf83, {Op::Lbu, Format::I, 31, 17, 0, 0xfffff800}},
        {0x8098a023, {Op::Sw, Format::S, 0, 17, 9, 0xfffff800}},
        {0x7e98afa3, {Op::Sw, Format::S, 0, 17, 9, 2047}},
        {0x7e98cfe3, {Op::Blt, Format::B, 0, 17, 9, 4094}},
        {0x8098c063, {Op::Blt, Format::B, 0, 17, 9, 0xfffff000}},
        {0x7fffffef, {Op::Jal, Format::J, 31, 0, 0, 1048574}},
        {0x80000fef, {Op::Jal, Format::J, 31, 0, 0, 0xfff00000}},
        {0x80001fb7, {Op::Lui, Format::U, 31, 0, 0, 0x80001000}},
        {0xffffff97, {Op::Auipc, Format::U, 31, 0, 0, 0xfffff000}},
        {0xfff88fe7, {Op::Jalr, Format::I, 31, 17, 0, 0xffffffff}},
        {0x00100073, {Op::Ebreak, Format::I}},
    };
    for (const auto& test_case : cases) {
        check(decode(test_case.word) == test_case.expected, "decode exact operation, operands and immediate");
    }
}

void split_immediates()
{
    // Each entry isolates a numbered input bit, starting with the lowest encoded offset bit.
    constexpr unsigned store_bits[]{7, 8, 9, 10, 11, 25, 26, 27, 28, 29, 30};
    constexpr unsigned branch_bits[]{8, 9, 10, 11, 25, 26, 27, 28, 29, 30, 7};
    constexpr unsigned jump_bits[]{21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 20, 12, 13, 14, 15, 16, 17, 18, 19};
    for (unsigned bit = 0; bit < std::size(store_bits); ++bit) {
        const auto decoded = decode(0x23u | (1u << store_bits[bit]));
        check(decoded && decoded->immediate == (1u << bit), "store immediate bit placement");
    }
    for (unsigned bit = 0; bit < std::size(branch_bits); ++bit) {
        const auto decoded = decode(0x63u | (1u << branch_bits[bit]));
        check(decoded && decoded->immediate == (2u << bit), "branch immediate bit placement");
    }
    for (unsigned bit = 0; bit < std::size(jump_bits); ++bit) {
        const auto decoded = decode(0x6fu | (1u << jump_bits[bit]));
        check(decoded && decoded->immediate == (2u << bit), "jump immediate bit placement");
    }
}

void field_restrictions()
{
    for (unsigned funct3 = 0; funct3 < 8; ++funct3) {
        for (unsigned funct7 = 0; funct7 < 128; ++funct7) {
            const auto bits = (funct7 << 25) | (31u << 20) | (funct3 << 12);
            const bool register_legal = funct7 == 0 || (funct7 == 0x20 && (funct3 == 0 || funct3 == 5));
            const bool immediate_legal = (funct3 != 1 && funct3 != 5) || funct7 == 0
                || (funct3 == 5 && funct7 == 0x20);
            check(decode(bits | 0x33u).has_value() == register_legal, "register ALU funct3/funct7 restriction");
            check(decode(bits | 0x13u).has_value() == immediate_legal, "immediate ALU and shift funct7 restriction");
        }
        const auto bits = funct3 << 12;
        check(decode(bits | 0x03u).has_value() == (funct3 < 3 || funct3 == 4 || funct3 == 5), "load funct3");
        check(decode(bits | 0x23u).has_value() == (funct3 < 3), "store funct3");
        check(decode(bits | 0x63u).has_value() == (funct3 < 2 || funct3 >= 4), "branch funct3");
        check(decode(bits | 0x67u).has_value() == (funct3 == 0), "JALR funct3");
    }
    for (unsigned bit = 7; bit < 32; ++bit) {
        check(!decode(0x00100073u ^ (1u << bit)), "only the exact EBREAK system word is recognized");
    }
    for (const auto word : {0x00000000u, 0xffffffffu, 0x00000001u, 0x02000033u, 0x0ff0000fu, 0x0000100fu, 0x30011073u}) {
        check(!decode(word), "unsupported or reserved instruction encoding");
    }
}

} // namespace

int main()
{
    operation_identity();
    operands_and_signed_boundaries();
    split_immediates();
    field_restrictions();
}

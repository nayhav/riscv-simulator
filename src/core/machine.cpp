#include "riscsim/machine.hpp"

#include "bits.hpp"
#include "riscsim/word.hpp"

#include <algorithm>
#include <bit>

namespace riscsim {
namespace {

using Op = Operation;

constexpr bool contains(std::uint32_t begin, std::uint32_t end, std::uint32_t address, std::size_t width) noexcept
{
    // Bound the address first so even a host-sized inspection cannot overflow the range check.
    return address >= begin && address <= end && width <= std::uint64_t{end} - address;
}

constexpr std::int32_t signed_value(std::uint32_t value) noexcept
{
    return std::bit_cast<std::int32_t>(value);
}

constexpr unsigned access_width(Op operation) noexcept
{
    switch (operation) {
    case Op::Lb: case Op::Lbu: case Op::Sb: return 1;
    case Op::Lh: case Op::Lhu: case Op::Sh: return 2;
    default: return 4; // LW and SW.
    }
}

constexpr std::optional<Fault> data_fault(std::uint32_t address, unsigned width, bool store) noexcept
{
    if (address % width != 0) {
        return Fault{store ? FaultCause::StoreAddressMisaligned : FaultCause::LoadAddressMisaligned, address, width};
    }
    if (!contains(store ? data_base : text_base, memory_end, address, width)) {
        return Fault{store ? FaultCause::StoreAccessFault : FaultCause::LoadAccessFault, address, width};
    }
    return std::nullopt;
}

struct Store {
    std::size_t offset;
    std::uint32_t value;
    unsigned width;
};

} // namespace

void Machine::load(const ProgramImage& image) noexcept
{
    const auto bytes = image.bytes();
    program_size_ = bytes.size();
    const auto text = std::span{memory_}.first<text_capacity>();
    const auto padding = std::copy(bytes.begin(), bytes.end(), text.begin());
    std::fill(padding, text.end(), std::uint8_t{0});
    reset();
}

std::optional<ImageError> Machine::load_hex(std::string_view source) noexcept
{
    return load_parsed(ProgramImage::from_hex(source));
}

std::optional<ImageError> Machine::load_binary(std::span<const std::uint8_t> source) noexcept
{
    return load_parsed(ProgramImage::from_binary(source));
}

std::optional<ImageError> Machine::load_parsed(const ImageResult& parsed) noexcept
{
    if (const auto* error = std::get_if<ImageError>(&parsed)) {
        return *error;
    }
    load(std::get<ProgramImage>(parsed));
    return std::nullopt;
}

void Machine::reset() noexcept
{
    std::ranges::fill(std::span{memory_}.last<data_capacity>(), std::uint8_t{0});
    state_ = {};
    terminal_.reset();
}

Snapshot Machine::snapshot() const noexcept { return state_; }
std::size_t Machine::program_size() const noexcept { return program_size_; }
std::optional<StepResult> Machine::terminal_result() const noexcept { return terminal_; }

std::optional<InstructionView> Machine::inspect_instruction(std::uint32_t address) const noexcept
{
    const auto text_end = text_base + static_cast<std::uint32_t>(program_size_);
    if (address % 4 != 0 || !contains(text_base, text_end, address, 4)) {
        return std::nullopt;
    }
    const auto bytes = std::span{memory_}.subspan(address - text_base).first<4>();
    const auto word = read_little_endian_word(bytes);
    return InstructionView{word, decode(word)};
}

bool Machine::read_memory(std::uint32_t address, std::span<std::uint8_t> destination) const noexcept
{
    if (!contains(text_base, memory_end, address, destination.size())) {
        return false;
    }
    const auto source = std::span{memory_}.subspan(address - text_base, destination.size());
    std::ranges::copy(source, destination.begin());
    return true;
}

StepResult Machine::stop(StepResult result) noexcept
{
    terminal_ = result;
    return result;
}

StepResult Machine::step() noexcept
{
    const auto pc = state_.pc;
    if (terminal_) {
        return *terminal_;
    }
    if (program_size_ == 0) {
        return {StepStatus::NoProgram, pc, std::nullopt, std::nullopt};
    }
    if (pc % 4 != 0) {
        return stop({StepStatus::Fault, pc, std::nullopt, Fault{FaultCause::InstructionAddressMisaligned, pc, 4u}});
    }
    const auto fetched = inspect_instruction(pc);
    if (!fetched) {
        return stop({StepStatus::Fault, pc, std::nullopt, Fault{FaultCause::InstructionAccessFault, pc, 4u}});
    }
    const auto word = fetched->word;
    if (!fetched->decoded) {
        return stop({StepStatus::Fault, pc, word, Fault{FaultCause::IllegalInstruction, std::nullopt, std::nullopt}});
    }

    const auto& instruction = *fetched->decoded;
    const auto lhs = state_.registers[instruction.rs1];
    const auto rhs = instruction.format == InstructionFormat::I
        ? instruction.immediate : state_.registers[instruction.rs2];
    const auto sequential_pc = pc + 4u;
    auto next_pc = sequential_pc;
    std::uint32_t result{};
    bool branch_taken = false;
    std::optional<Store> store;

    switch (instruction.operation) {
    case Op::Add: case Op::Addi: result = lhs + rhs; break;
    case Op::Sub: result = lhs - rhs; break;
    case Op::Sll: case Op::Slli: result = lhs << (rhs & 31u); break;
    case Op::Slt: case Op::Slti: result = signed_value(lhs) < signed_value(rhs); break;
    case Op::Sltu: case Op::Sltiu: result = lhs < rhs; break;
    case Op::Xor: case Op::Xori: result = lhs ^ rhs; break;
    case Op::Srl: case Op::Srli: result = lhs >> (rhs & 31u); break;
    case Op::Sra: case Op::Srai: result = static_cast<std::uint32_t>(signed_value(lhs) >> (rhs & 31u)); break;
    case Op::Or: case Op::Ori: result = lhs | rhs; break;
    case Op::And: case Op::Andi: result = lhs & rhs; break;
    case Op::Lui: result = instruction.immediate; break;
    case Op::Auipc: result = pc + instruction.immediate; break;
    case Op::Beq: branch_taken = lhs == rhs; break;
    case Op::Bne: branch_taken = lhs != rhs; break;
    case Op::Blt: branch_taken = signed_value(lhs) < signed_value(rhs); break;
    case Op::Bge: branch_taken = signed_value(lhs) >= signed_value(rhs); break;
    case Op::Bltu: branch_taken = lhs < rhs; break;
    case Op::Bgeu: branch_taken = lhs >= rhs; break;
    case Op::Jal:
        result = sequential_pc;
        next_pc = pc + instruction.immediate;
        break;
    case Op::Jalr:
        result = sequential_pc;
        next_pc = (lhs + instruction.immediate) & ~std::uint32_t{1};
        break;
    case Op::Lb: case Op::Lh: case Op::Lw: case Op::Lbu: case Op::Lhu: {
        const auto width = access_width(instruction.operation);
        const auto address = lhs + instruction.immediate;
        if (const auto fault = data_fault(address, width, false)) {
            return stop({StepStatus::Fault, pc, word, fault});
        }

        const auto bytes = std::span{memory_}.subspan(address - text_base);
        if (width == 4) {
            result = read_little_endian_word(bytes.first<4>());
        } else {
            result = bytes[0];
            if (width == 2) {
                result |= std::uint32_t{bytes[1]} << 8;
            }
            if (instruction.operation == Op::Lb || instruction.operation == Op::Lh) {
                result = detail::sign_extend(result, width * 8u);
            }
        }
        break;
    }
    case Op::Sb: case Op::Sh: case Op::Sw: {
        const auto width = access_width(instruction.operation);
        const auto address = lhs + instruction.immediate;
        if (const auto fault = data_fault(address, width, true)) {
            return stop({StepStatus::Fault, pc, word, fault});
        }
        store = Store{address - text_base, rhs, width};
        break;
    }
    case Op::Ebreak:
        return stop({StepStatus::Halted, pc, word, std::nullopt});
    }

    if (branch_taken) {
        next_pc = pc + instruction.immediate;
    }
    if (next_pc % 4 != 0) {
        return stop({StepStatus::Fault, pc, word, Fault{FaultCause::InstructionAddressMisaligned, next_pc, 4u}});
    }

    // Commit only after all of the current instruction's effects have been checked.
    if (store) {
        for (unsigned byte = 0; byte < store->width; ++byte) {
            memory_[store->offset + byte] = static_cast<std::uint8_t>(store->value >> (byte * 8));
        }
    }
    if (instruction.rd != 0) {
        state_.registers[instruction.rd] = result;
    }
    state_.pc = next_pc;
    ++state_.retired;
    return {StepStatus::Retired, pc, word, std::nullopt};
}

} // namespace riscsim

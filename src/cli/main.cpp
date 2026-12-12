#include "riscsim/debug_session.hpp"
#include "riscsim/disassembly.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <format>
#include <fstream>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace riscsim;

enum class Command { Load, Step, Run, Reset, Break, Regs, Pc, Disasm, Mem, Help, Quit };

struct CommandHelp {
    Command command;
    std::string_view name;
    std::string_view usage;
    std::string_view description;
    std::size_t minimum;
    std::size_t maximum;
};

constexpr std::array commands{
    CommandHelp{Command::Load, "load", "load <file>", "Load a .hex or .bin image and clear breakpoints.", 1, 1},
    CommandHelp{Command::Step, "step", "step", "Attempt one instruction, bypassing a breakpoint at the current PC.", 0, 0},
    CommandHelp{Command::Run, "run", "run [limit]", "Run to a stop. The default limit is 1,000,000 retired instructions.", 0, 1},
    CommandHelp{Command::Reset, "reset", "reset", "Reset the loaded image and retain its breakpoints.", 0, 0},
    CommandHelp{Command::Break, "break", "break add <addr> | break remove <addr> | break list", "Manage breakpoints on loaded instructions.", 1, 2},
    CommandHelp{Command::Regs, "regs", "regs [xN]", "Display all registers or one of x0 through x31.", 0, 1},
    CommandHelp{Command::Pc, "pc", "pc", "Display the current PC and retired-instruction count.", 0, 0},
    CommandHelp{Command::Disasm, "disasm", "disasm [addr] [count]", "Display up to 64 loaded words. Defaults to eight words from the PC.", 0, 2},
    CommandHelp{Command::Mem, "mem", "mem <addr> <bytes>", "Display 1 to 256 mapped bytes. Unaligned addresses are accepted.", 2, 2},
    CommandHelp{Command::Help, "help", "help [command]", "Show commands or detailed command usage.", 0, 1},
    CommandHelp{Command::Quit, "quit", "quit", "End the session.", 0, 0},
};

constexpr std::string_view invocation = "Usage: riscsim [--batch] [program.hex|program.bin]\n";
constexpr std::string_view whitespace = " \t\r";

const CommandHelp* find_command(std::string_view name)
{
    const auto command = std::ranges::find(commands, name, &CommandHelp::name);
    return command == commands.end() ? nullptr : &*command;
}

using Tokens = std::vector<std::string_view>;

std::optional<Tokens> tokenize(std::string_view line)
{
    if (line.find('\0') != std::string_view::npos) {
        return std::nullopt;
    }
    Tokens tokens;
    while (true) {
        const auto start = line.find_first_not_of(whitespace);
        if (start == std::string_view::npos) {
            return tokens;
        }
        line.remove_prefix(start);
        const auto marker = line.front();
        if (marker == '"' || marker == '\'') {
            const auto end = line.find(marker, 1);
            if (end == std::string_view::npos ||
                (end + 1 < line.size() && whitespace.find(line[end + 1]) == std::string_view::npos)) {
                return std::nullopt;
            }
            tokens.push_back(line.substr(1, end - 1));
            line.remove_prefix(end + 1);
        } else {
            const auto end = line.find_first_of(whitespace);
            const auto token = line.substr(0, end);
            if (token.find('"') != std::string_view::npos) {
                return std::nullopt;
            }
            tokens.push_back(token);
            line.remove_prefix(token.size());
        }
    }
}

template <class Unsigned>
std::optional<Unsigned> parse_number(std::string_view text, bool allow_hex = true)
{
    int base = 10;
    if (allow_hex && (text.starts_with("0x") || text.starts_with("0X"))) {
        text.remove_prefix(2);
        base = 16;
    }
    if (text.empty()) {
        return std::nullopt;
    }
    Unsigned number{};
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, number, base);
    if (result.ec != std::errc{} || result.ptr != end) {
        return std::nullopt;
    }
    return number;
}

constexpr std::string_view fault_name(FaultCause cause)
{
    switch (cause) {
    case FaultCause::IllegalInstruction: return "IllegalInstruction";
    case FaultCause::InstructionAddressMisaligned: return "InstructionAddressMisaligned";
    case FaultCause::InstructionAccessFault: return "InstructionAccessFault";
    case FaultCause::LoadAddressMisaligned: return "LoadAddressMisaligned";
    case FaultCause::LoadAccessFault: return "LoadAccessFault";
    case FaultCause::StoreAddressMisaligned: return "StoreAddressMisaligned";
    case FaultCause::StoreAccessFault: return "StoreAccessFault";
    }
    return "UnknownFault";
}

void print_help()
{
    for (const auto& command : commands) {
        std::cout << std::format("{:<52} {}\n", command.usage, command.description);
    }
    std::cout << "Use decimal or 0x-prefixed hex addresses. Quote file paths that contain spaces.\n";
}

class Console {
public:
    bool load_file(std::string_view filename);
    int read_commands(bool batch);
    int exit_status() const noexcept { return exit_status_; }

private:
    bool execute(const Tokens& tokens);
    void error(std::string_view message, std::string_view usage = {});
    void report(DebugResult result);
    void run(std::span<const std::string_view> args, std::string_view usage);
    void breakpoint(std::span<const std::string_view> args, std::string_view usage);
    void registers(std::span<const std::string_view> args, std::string_view usage);
    void instructions(std::span<const std::string_view> args, std::string_view usage);
    void memory(std::span<const std::string_view> args, std::string_view usage);

    DebugSession session_;
    int exit_status_{};
};

void Console::error(std::string_view message, std::string_view usage)
{
    exit_status_ = 2;
    std::cerr << "Error: " << message << '\n';
    if (!usage.empty()) {
        std::cerr << "Usage: " << usage << '\n';
    }
}

bool Console::load_file(std::string_view filename)
{
    const auto dot = filename.rfind('.');
    std::string suffix{dot == std::string_view::npos ? std::string_view{} : filename.substr(dot)};
    for (auto& ch : suffix) {
        if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch + ('a' - 'A'));
        }
    }
    if (suffix != ".hex" && suffix != ".bin") {
        error("Expected a .hex or .bin file", "load <file>");
        return false;
    }

    std::ifstream input{std::string{filename}, std::ios::binary};
    if (!input) {
        error(std::format("Cannot open \"{}\"", filename));
        return false;
    }
    const auto limit = suffix == ".hex" ? max_hex_source_bytes : text_capacity;
    std::vector<std::uint8_t> bytes(limit + 1);
    input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (input.bad() || (input.fail() && !input.eof())) {
        error(std::format("Cannot read \"{}\"", filename));
        return false;
    }
    const auto size = static_cast<std::size_t>(input.gcount());
    if (size > limit) {
        error(std::format("\"{}\" exceeds the {}-byte {} file limit", filename, limit, suffix));
        return false;
    }

    const auto failure = suffix == ".hex"
        ? session_.load_hex({reinterpret_cast<const char*>(bytes.data()), size})
        : session_.load_binary(std::span{bytes}.first(size));
    if (failure) {
        const auto detail = failure->line ? std::format("line {}", *failure->line)
                                          : std::format("{} input bytes", failure->input_bytes);
        error(std::format("\"{}\" ({}): {}", filename, detail, image_error_message(failure->code)));
        return false;
    }
    std::cout << std::format("Loaded {} bytes from \"{}\"\n", session_.program_size(), filename);
    return true;
}

void Console::report(DebugResult result)
{
    const auto location = std::format("pc=0x{:08x} retired={}", result.pc, result.retired);
    switch (result.reason) {
    case DebugReason::NoProgram: error("Load a program first", "load <file>"); break;
    case DebugReason::InvalidBudget: error("Run limit must be positive", "run [limit]"); break;
    case DebugReason::Ready: std::cout << "Reset " << location << '\n'; break;
    case DebugReason::Stepped:
        std::cout << std::format("Stepped 0x{:08x} {}\n", result.instruction->pc, location);
        break;
    case DebugReason::Breakpoint: std::cout << "Breakpoint " << location << '\n'; break;
    case DebugReason::Halted: std::cout << "Halted (EBREAK) " << location << '\n'; break;
    case DebugReason::BudgetExhausted: std::cout << "Budget exhausted " << location << '\n'; break;
    case DebugReason::Paused: std::cout << "Paused " << location << '\n'; break;
    case DebugReason::Fault: {
        exit_status_ = std::max(exit_status_, 1);
        const auto& instruction = *result.instruction;
        const auto& fault = *instruction.fault;
        std::cout << std::format("Fault ({}) {}", fault_name(fault.cause), location);
        if (instruction.word) {
            std::cout << std::format(" word=0x{:08x}", *instruction.word);
        }
        if (fault.address) {
            std::cout << std::format(" address=0x{:08x}", *fault.address);
        }
        if (fault.width) {
            std::cout << std::format(" width={}", *fault.width);
        }
        std::cout << '\n';
        break;
    }
    case DebugReason::Running: break;
    }
}

void Console::run(std::span<const std::string_view> args, std::string_view usage)
{
    auto limit = std::optional{default_run_budget};
    if (!args.empty()) {
        limit = parse_number<std::uint64_t>(args[0]);
    }
    if (!limit || *limit == 0) {
        error("Run limit must be a positive 64-bit integer", usage);
        return;
    }
    auto result = session_.begin_run(*limit);
    while (result.reason == DebugReason::Running) {
        result = session_.run_slice(4096);
    }
    report(result);
}

void Console::breakpoint(std::span<const std::string_view> args, std::string_view usage)
{
    if (args.size() == 1 && args[0] == "list") {
        const auto addresses = session_.breakpoints();
        if (addresses.empty()) {
            std::cout << "No breakpoints\n";
        }
        for (const auto address : addresses) {
            std::cout << std::format("0x{:08x}\n", address);
        }
        return;
    }
    if (args.size() != 2 || (args[0] != "add" && args[0] != "remove")) {
        error("Expected break add, break remove, or break list", usage);
        return;
    }
    const auto address = parse_number<std::uint32_t>(args[1]);
    if (!address) {
        error("Expected a 32-bit address", usage);
        return;
    }
    const auto status = args[0] == "add" ? session_.add_breakpoint(*address) : session_.remove_breakpoint(*address);
    switch (status) {
    case BreakpointStatus::Added: std::cout << std::format("Added breakpoint 0x{:08x}\n", *address); break;
    case BreakpointStatus::AlreadyPresent: std::cout << std::format("Breakpoint already set at 0x{:08x}\n", *address); break;
    case BreakpointStatus::Removed: std::cout << std::format("Removed breakpoint 0x{:08x}\n", *address); break;
    case BreakpointStatus::NotFound: std::cout << std::format("No breakpoint at 0x{:08x}\n", *address); break;
    case BreakpointStatus::InvalidAddress: error("Breakpoint requires an aligned, loaded instruction address", usage); break;
    }
}

void Console::registers(std::span<const std::string_view> args, std::string_view usage)
{
    const auto state = session_.snapshot();
    if (args.empty()) {
        for (std::size_t reg = 0; reg < state.registers.size(); ++reg) {
            std::cout << std::format("x{}=0x{:08x}\n", reg, state.registers[reg]);
        }
        return;
    }
    const auto text = args[0];
    const auto reg = text.starts_with('x') ? parse_number<unsigned>(text.substr(1), false) : std::nullopt;
    if (!reg || *reg >= state.registers.size()) {
        error("Expected a register name from x0 to x31", usage);
        return;
    }
    std::cout << std::format("x{}=0x{:08x}\n", *reg, state.registers[*reg]);
}

void Console::instructions(std::span<const std::string_view> args, std::string_view usage)
{
    const auto pc = session_.snapshot().pc;
    const auto address = args.empty() ? std::optional{pc} : parse_number<std::uint32_t>(args[0]);
    const auto count = args.size() < 2 ? std::optional{8u} : parse_number<unsigned>(args[1]);
    if (!address || !count || *count == 0 || *count > max_disassembly_inspection) {
        error("Expected a 32-bit start address and 1 to 64 instructions", usage);
        return;
    }
    const auto inspection = session_.inspect_instructions(*address, *count);
    if (const auto* rows = std::get_if<std::vector<InstructionAt>>(&inspection)) {
        for (const auto& row : *rows) {
            std::cout << std::format("{} 0x{:08x}  0x{:08x}  {}\n", row.address == pc ? '>' : ' ', row.address,
                                     row.instruction.word, disassemble(row.instruction, row.address));
        }
    } else {
        error("Disassembly requires an aligned, loaded instruction address", usage);
    }
}

void Console::memory(std::span<const std::string_view> args, std::string_view usage)
{
    const auto address = parse_number<std::uint32_t>(args[0]);
    const auto count = parse_number<unsigned>(args[1]);
    if (!address || !count || *count == 0 || *count > max_memory_inspection) {
        error("Expected a 32-bit start address and 1 to 256 bytes", usage);
        return;
    }
    const auto inspection = session_.inspect_memory(*address, *count);
    const auto* bytes = std::get_if<std::vector<std::uint8_t>>(&inspection);
    if (!bytes) {
        error("Memory range is outside mapped memory", usage);
        return;
    }
    for (unsigned index = 0; index < bytes->size(); ++index) {
        if (index % 16 == 0) {
            std::cout << std::format("0x{:08x}:", *address + index);
        }
        std::cout << std::format(" {:02x}", (*bytes)[index]);
        if (index % 16 == 15 || index + 1 == bytes->size()) {
            std::cout << '\n';
        }
    }
}

bool Console::execute(const Tokens& tokens)
{
    const auto* help = find_command(tokens.front());
    if (!help) {
        error(std::format("Unknown command \"{}\". Use help to list commands.", tokens.front()));
        return true;
    }
    const auto args = std::span{tokens}.subspan(1);
    if (args.size() < help->minimum || args.size() > help->maximum) {
        error("Wrong number of arguments", help->usage);
        return true;
    }

    switch (help->command) {
    case Command::Load: load_file(args[0]); break;
    case Command::Step: report(session_.step()); break;
    case Command::Run: run(args, help->usage); break;
    case Command::Reset: session_.reset(); report(session_.last_result()); break;
    case Command::Break: breakpoint(args, help->usage); break;
    case Command::Regs: registers(args, help->usage); break;
    case Command::Pc: {
        const auto state = session_.snapshot();
        std::cout << std::format("pc=0x{:08x} retired={}\n", state.pc, state.retired);
        break;
    }
    case Command::Disasm: instructions(args, help->usage); break;
    case Command::Mem: memory(args, help->usage); break;
    case Command::Help:
        if (args.empty()) {
            print_help();
        } else if (const auto* topic = find_command(args[0])) {
            std::cout << std::format("Usage: {}\n{}\n", topic->usage, topic->description);
        } else {
            error("Unknown help topic", help->usage);
        }
        break;
    case Command::Quit: return false;
    }
    return true;
}

int Console::read_commands(bool batch)
{
    std::string line;
    while (true) {
        if (!batch) {
            std::cout << "riscsim> " << std::flush;
        }
        if (!std::getline(std::cin, line)) {
            if (std::cin.bad() || !std::cin.eof()) {
                error("Cannot read commands from standard input");
            }
            break;
        }
        const auto tokens = tokenize(line);
        if (!tokens) {
            error("Invalid quoted argument or embedded NUL. Use matching quotes around a whole argument.");
        } else if (!tokens->empty() && !execute(*tokens)) {
            break;
        }
    }
    return exit_status_;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc == 2 && (std::string_view{argv[1]} == "--help" || std::string_view{argv[1]} == "-h")) {
        std::cout << invocation;
        print_help();
        return 0;
    }
    bool batch = false;
    std::optional<std::string_view> image;
    for (int index = 1; index < argc; ++index) {
        const std::string_view arg = argv[index];
        if (arg == "--batch" && !batch) {
            batch = true;
        } else if (!arg.starts_with('-') && !image) {
            image = arg;
        } else {
            std::cerr << std::format("Error: Unexpected argument \"{}\"\n", arg) << invocation;
            return 2;
        }
    }

    Console console;
    if (image && !console.load_file(*image)) {
        return console.exit_status();
    }
    return console.read_commands(batch);
}

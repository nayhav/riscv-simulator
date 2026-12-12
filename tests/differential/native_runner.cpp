#include "riscsim/machine.hpp"

#include <charconv>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <span>
#include <string_view>
#include <vector>

namespace {

bool parse_unsigned(std::string_view text, std::uint32_t& value)
{
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

void print_bytes(std::span<const std::uint8_t> bytes)
{
    for (const auto byte : bytes) {
        std::cout << std::setw(2) << unsigned{byte};
    }
}

struct Window {
    std::uint32_t address;
    std::vector<std::uint8_t> bytes;
};

} // namespace

int main(int argc, char** argv)
{
    using namespace riscsim;

    std::uint32_t steps{};
    if (argc < 5 || argc % 2 == 0 || !parse_unsigned(argv[2], steps)) {
        std::cerr << "Usage: riscsim_differential IMAGE STEPS ADDRESS SIZE [ADDRESS SIZE ...]\n"
                  << "Use decimal values for steps, addresses and sizes.\n";
        return 1;
    }

    std::ifstream input(argv[1], std::ios::binary);
    std::vector<std::uint8_t> image(text_capacity + 1);
    input.read(reinterpret_cast<char*>(image.data()), image.size());
    if (!input.eof() || input.bad()) {
        std::cerr << "Cannot read image within the text capacity\n";
        return 1;
    }
    image.resize(static_cast<std::size_t>(input.gcount()));
    Machine machine;
    if (machine.load_binary(image)) {
        std::cerr << "Invalid binary image\n";
        return 1;
    }

    std::vector<Window> windows;
    for (int index = 3; index < argc; index += 2) {
        std::uint32_t address{}, size{};
        if (!parse_unsigned(argv[index], address) || !parse_unsigned(argv[index + 1], size) ||
            address < data_base || address >= memory_end || size == 0 || size > memory_end - address) {
            std::cerr << "Invalid data window\n";
            return 1;
        }
        windows.push_back({address, std::vector<std::uint8_t>(size)});
    }

    std::vector<std::uint8_t> text(machine.program_size());
    if (text.size() != image.size() || !machine.read_memory(text_base, text)) {
        std::cerr << "Cannot inspect the loaded instruction bytes\n";
        return 1;
    }
    std::cout << std::hex << std::setfill('0') << "text ";
    print_bytes(text);
    std::cout << '\n';

    for (std::uint64_t checkpoint = 0; checkpoint <= steps; ++checkpoint) {
        const auto snapshot = machine.snapshot();
        std::cout << std::dec << snapshot.retired << ' ' << std::hex << std::setw(8) << snapshot.pc;
        for (const auto reg : snapshot.registers) {
            std::cout << ' ' << std::setw(8) << reg;
        }
        for (auto& window : windows) {
            if (!machine.read_memory(window.address, window.bytes)) {
                std::cerr << "Cannot inspect the requested data window\n";
                return 1;
            }
            std::cout << ' ';
            print_bytes(window.bytes);
        }
        std::cout << '\n';
        if (checkpoint == steps) {
            break;
        }

        const auto next = machine.inspect_instruction(snapshot.pc);
        if (next && next->word == 0x00100073u) {
            std::cerr << "Reached EBREAK before the final checkpoint\n";
            break;
        }
        const auto result = machine.step();
        if (result.status != StepStatus::Retired) {
            std::cerr << "Native step did not retire at PC 0x" << std::hex << result.pc;
            if (result.word) {
                std::cerr << " word 0x" << std::setw(8) << std::setfill('0') << *result.word;
            }
            if (result.fault) {
                std::cerr << ", fault cause " << std::dec << static_cast<int>(result.fault->cause);
            }
            std::cerr << '\n';
            break;
        }
    }
    return std::cout ? 0 : 1;
}

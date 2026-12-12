#include "../test_support.hpp"

#include <fstream>
#include <iterator>
#include <string>

int main(int argc, char** argv)
{
    using namespace riscsim;
    using test::check;

    check(argc == 2, "expected the sample hex path");
    std::ifstream input{argv[1], std::ios::binary};
    check(input.is_open(), "open the checked-in sample");
    const std::string hex{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    Machine machine;
    check(!machine.load_hex(hex), "load the checked-in sample through the public API");

    StepResult stop = machine.step();
    for (unsigned steps = 1; steps < 64 && stop.status == StepStatus::Retired; ++steps) {
        stop = machine.step();
    }
    check(stop == StepResult{StepStatus::Halted, 0x8000001c, 0x00100073, {}}, "sum loop reaches its EBREAK");

    Snapshot expected;
    expected.pc = 0x8000001c;
    expected.retired = 34;
    expected.registers[5] = 0x80004000;
    expected.registers[10] = 55;
    check(machine.snapshot() == expected, "sum loop final register file, PC, and retired count");
    std::array<std::uint8_t, 8> memory{};
    check(machine.read_memory(0x80004000, memory) && memory == std::array<std::uint8_t, 8>{0x37, 0, 0, 0, 0, 0, 0, 0},
          "sum loop stores 55 in little-endian RAM and leaves the next word zero");
}

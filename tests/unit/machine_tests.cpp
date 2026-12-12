#include "../test_support.hpp"

namespace {

using namespace riscsim;
using test::check;
using test::load_words;
using test::retire;

void check_fault(Machine& machine, const StepResult& expected)
{
    const auto before = machine.snapshot();
    std::vector<std::uint8_t> memory_before(text_capacity + data_capacity);
    std::vector<std::uint8_t> memory_after(memory_before.size());
    check(machine.read_memory(text_base, memory_before), "read full memory before fault");
    check(machine.step() == expected, "structured fault result");
    check(machine.terminal_result() == expected && machine.step() == expected, "fault is terminal and repeatable");
    check(machine.snapshot() == before, "fault preserves all registers, PC and retired count");
    check(machine.read_memory(text_base, memory_after) && memory_before == memory_after,
          "fault preserves every mapped byte");
}

void arithmetic_and_logic()
{
    struct Case {
        std::string_view name;
        std::uint32_t word;
        std::uint32_t result;
    };
    constexpr Case cases[]{
        {"ADD wrap into sign bit", 0x00628533, 0x80000000},
        {"SUB wrap across signed minimum", 0x40608533, 0x7fffffff},
        {"SLL count 33", 0x00311533, 0xfffffffe},
        {"SLL count 32", 0x00411533, 0xffffffff},
        {"SLL count 31", 0x00731533, 0x80000000},
        {"SLT signed negatives", 0x0020a533, 1},
        {"SLTU unsigned negatives", 0x0020b533, 1},
        {"SLT regards the sign bit", 0x0060a533, 1},
        {"SLTU regards the high bit as magnitude", 0x0060b533, 0},
        {"SLT positive versus negative", 0x00132533, 0},
        {"SLTU small positive versus high bit", 0x00133533, 1},
        {"XOR", 0x0020c533, 0x7fffffff},
        {"SRL count 33", 0x0030d533, 0x40000000},
        {"SRA count 31", 0x4070d533, 0xffffffff},
        {"SRA count 32", 0x4040d533, 0x80000000},
        {"SRA positive value keeps the top bit clear", 0x4032d533, 0x3fffffff},
        {"OR", 0x0060e533, 0x80000001},
        {"AND", 0x0020f533, 0x80000000},
        {"ADDI signed wrap", 0x00128513, 0x80000000},
        {"ADDI unsigned wrap", 0x00110513, 0},
        {"SLTI negative immediate", 0xfff0a513, 1},
        {"SLTIU sign extends before unsigned comparison", 0xfff0b513, 1},
        {"XORI with -1", 0xfff0c513, 0x7fffffff},
        {"ORI with -2048", 0x80006513, 0xfffff800},
        {"ANDI with 2047", 0x7ff17513, 0x000007ff},
        {"SLLI by 31", 0x01f31513, 0x80000000},
        {"SLLI by zero", 0x00009513, 0x80000000},
        {"SRLI by 31", 0x01f0d513, 1},
        {"SRLI by zero", 0x0000d513, 0x80000000},
        {"SRAI by 31", 0x41f0d513, 0xffffffff},
        {"SRAI by zero", 0x4000d513, 0x80000000},
        {"LUI", 0xdeadb537, 0xdeadb000},
        {"AUIPC uses the instruction PC and wraps", 0x80000517, 28},
    };
    Machine machine;
    for (const auto& test_case : cases) {
        // x1=INT_MIN, x2=-1, x3=33, x4=32, x5=INT_MAX, x6=1, x7=31.
        load_words(machine, {0x800000b7, 0xfff00113, 0x02100193, 0x02000213, 0xfff08293, 0x00100313, 0x01f00393,
                             test_case.word});
        retire(machine, 7);
        auto expected = machine.snapshot();
        expected.pc = 0x80000020;
        expected.retired = 8;
        expected.registers[10] = test_case.result;
        const StepResult result{StepStatus::Retired, 0x8000001c, test_case.word, {}};
        check(machine.step() == result && machine.snapshot() == expected, test_case.name);
    }

    load_words(machine, {0x00100013, 0xfffff037, 0x00700193, 0x0040006f});
    retire(machine, 4);
    check(machine.snapshot().registers[0] == 0 && machine.snapshot().registers[3] == 7,
          "ADD, LUI and JAL writes to x0 are discarded, and reads see zero");
}

void conditional_branches()
{
    struct Case {
        std::string_view name;
        std::uint32_t word;
        std::uint32_t next_pc;
    };
    constexpr Case cases[]{
        {"BEQ taken", 0x00308463, 0x80000014}, {"BEQ untaken", 0x00208463, 0x80000010},
        {"BNE taken", 0x00209463, 0x80000014}, {"BNE untaken", 0x00309463, 0x80000010},
        {"BLT taken", 0x0020c463, 0x80000014}, {"BLT untaken", 0x00114463, 0x80000010},
        {"BGE taken on equality", 0x0030d463, 0x80000014}, {"BGE untaken", 0x0020d463, 0x80000010},
        {"BLTU taken", 0x00116463, 0x80000014}, {"BLTU untaken", 0x0020e463, 0x80000010},
        {"BGEU taken", 0x0020f463, 0x80000014}, {"BGEU untaken", 0x00117463, 0x80000010},
        {"BGEU taken on equality", 0x0030f463, 0x80000014},
    };
    Machine machine;
    for (const auto& test_case : cases) {
        load_words(machine, {0xfff00093, 0x00100113, 0xfff00193, test_case.word, 0x00000013, 0x00100073});
        retire(machine, 3);
        auto expected = machine.snapshot();
        expected.pc = test_case.next_pc;
        expected.retired = 4;
        retire(machine, 1);
        check(machine.snapshot() == expected, test_case.name);
    }

    load_words(machine, {0x00001163, 0x00100073}); // bne x0,x0,+2
    retire(machine, 1);
    check(machine.snapshot().pc == 0x80000004, "untaken branch skips misaligned target check");
    load_words(machine, {0x00000163}); // beq x0,x0,+2
    check_fault(machine, {StepStatus::Fault, 0x80000000, 0x00000163,
                          Fault{FaultCause::InstructionAddressMisaligned, 0x80000002, 4u}});
}

void jumps_and_fetch()
{
    Machine machine;
    load_words(machine, {0x008002ef, 0x00100073, 0xff9ff36f}); // JAL x5,+8; JAL x6,-8
    retire(machine, 1);
    check(machine.snapshot().pc == 0x80000008 && machine.snapshot().registers[5] == 0x80000004, "JAL forward and link");
    retire(machine, 1);
    check(machine.snapshot().pc == 0x80000000 && machine.snapshot().registers[6] == 0x8000000c, "JAL backward and link");

    load_words(machine, {0x00000297, 0x01528293, 0xffc282e7, 0x00000000, 0x00100073});
    retire(machine, 3);
    check(machine.snapshot().pc == 0x80000010 && machine.snapshot().registers[5] == 0x8000000c,
          "JALR reads old rd == rs1, adds negative offset and clears bit zero");
    check(machine.step().status == StepStatus::Halted, "the skipped illegal word does not fault");

    load_words(machine, {0x00000297, 0x00328293, 0x000282e7});
    retire(machine, 2);
    check_fault(machine, {StepStatus::Fault, 0x80000008, 0x000282e7,
                          Fault{FaultCause::InstructionAddressMisaligned, 0x80000002, 4u}});
    load_words(machine, {0x00100293, 0x002002ef});
    retire(machine, 1);
    check_fault(machine, {StepStatus::Fault, 0x80000004, 0x002002ef,
                          Fault{FaultCause::InstructionAddressMisaligned, 0x80000006, 4u}});

    load_words(machine, {0x000042ef}); // jal x5,0x4000 to data.
    retire(machine, 1);
    check(machine.snapshot().pc == 0x80004000 && machine.snapshot().registers[5] == 0x80000004,
          "aligned JAL into data retires before the fetch fault");
    check_fault(machine, {StepStatus::Fault, 0x80004000, {}, Fault{FaultCause::InstructionAccessFault, 0x80004000, 4u}});

    load_words(machine, {0xffc00293, 0x00428367}); // x5=-4; jalr x6,4(x5) wraps to zero.
    retire(machine, 2);
    check(machine.snapshot().pc == 0 && machine.snapshot().registers[6] == 0x80000008, "JALR address wraps modulo 2^32");
    check_fault(machine, {StepStatus::Fault, 0, {}, Fault{FaultCause::InstructionAccessFault, 0u, 4u}});

    load_words(machine, {0x00000013});
    retire(machine, 1);
    check_fault(machine, {StepStatus::Fault, 0x80000004, {}, Fault{FaultCause::InstructionAccessFault, 0x80000004, 4u}});

    load_words(machine, {0x0000006f}); // jal x0,0
    retire(machine, 17);
    check(machine.snapshot().pc == text_base && machine.snapshot().retired == 17, "bounded host stepping of a guest loop");
}

void memory_operations()
{
    Machine machine;
    load_words(machine, {0x800040b7, 0x80ff8137, 0xf0110113, 0x0020a023, // x1=data base, x2=0x80ff7f01; sw.
                         0x00208183, 0x00209203, 0x0000a283, 0x0030c303, 0x0020d383,
                         0x00108403, 0x00009483, 0x0000a003, 0x002080a3, 0x00209123});
    retire(machine, 4);
    std::array<std::uint8_t, 5> bytes{};
    check(machine.read_memory(data_base, bytes) && bytes == std::array<std::uint8_t, 5>{1, 0x7f, 0xff, 0x80, 0},
          "SW writes four little-endian lanes");
    retire(machine, 8);
    const auto registers = machine.snapshot().registers;
    check(registers[3] == 0xffffffff && registers[4] == 0xffff80ff && registers[5] == 0x80ff7f01,
          "LB, LH and LW results");
    check(registers[6] == 0x80 && registers[7] == 0x80ff && registers[8] == 0x7f && registers[9] == 0x7f01,
          "LBU, LHU and positive signed loads");
    check(registers[0] == 0, "valid LW to x0 retires with x0 preserved");
    retire(machine, 1);
    check(machine.read_memory(data_base, bytes) && bytes == std::array<std::uint8_t, 5>{1, 1, 0xff, 0x80, 0},
          "SB writes only its byte lane");
    retire(machine, 1);
    check(machine.read_memory(data_base, bytes) && bytes == std::array<std::uint8_t, 5>{1, 1, 1, 0x7f, 0},
          "SH writes exactly two little-endian lanes");

    load_words(machine, {0x800100b7, 0x80ff8137, 0xf0110113, 0xfe20ae23, 0xfe209f23, 0xfe208fa3,
                         0xfff0c183, 0xffe0d203, 0xffc0a283});
    retire(machine, 9);
    const auto end_registers = machine.snapshot().registers;
    check(end_registers[3] == 1 && end_registers[4] == 0x0101 && end_registers[5] == 0x01017f01,
          "final valid byte, halfword and word, using negative offsets");

    load_words(machine, {0x800000b7, 0x0000a103, 0x0400a183});
    retire(machine, 3);
    check(machine.snapshot().registers[2] == 0x800000b7 && machine.snapshot().registers[3] == 0,
          "guest loads may read text and zero-filled text padding");
    check(machine.read_memory(data_base - 2, bytes) && bytes == std::array<std::uint8_t, 5>{},
          "inspection can span text and data without guest alignment requirements");
    bytes.fill(0xaa);
    check(!machine.read_memory(memory_end - 1, bytes) && !machine.read_memory(text_base - 1, bytes)
              && !machine.read_memory(0xffffffff, bytes) && bytes == std::array<std::uint8_t, 5>{0xaa, 0xaa, 0xaa, 0xaa, 0xaa},
          "failed inspections preserve the destination and reject wrapping ranges");
    check(machine.read_memory(memory_end, {}) && !machine.read_memory(memory_end + 1, {}), "empty inspection at mapped end");
}

void data_faults_and_illegal_words()
{
    struct Case {
        std::uint32_t base_setup;
        std::uint32_t word;
        Fault fault;
    };
    constexpr Case cases[]{
        {0x800000b7, 0x0020a123, {FaultCause::StoreAddressMisaligned, 0x80000002, 4u}},
        {0x800000b7, 0x0020a023, {FaultCause::StoreAccessFault, 0x80000000, 4u}},
        {0x800040b7, 0x00002003, {FaultCause::LoadAccessFault, 0u, 4u}},
        {0x800040b7, 0xfff01003, {FaultCause::LoadAddressMisaligned, 0xffffffff, 2u}},
        {0x800040b7, 0x0010a283, {FaultCause::LoadAddressMisaligned, 0x80004001, 4u}},
        {0x800100b7, 0xfe20af23, {FaultCause::StoreAddressMisaligned, 0x8000fffe, 4u}},
        {0x800100b7, 0x0020a023, {FaultCause::StoreAccessFault, 0x80010000, 4u}},
        {0x800040b7, 0xffc02283, {FaultCause::LoadAccessFault, 0xfffffffc, 4u}},
        {0xfff00093, 0x0010c003, {FaultCause::LoadAccessFault, 0u, 1u}},
        {0x800040b7, 0xfff04283, {FaultCause::LoadAccessFault, 0xffffffff, 1u}},
        {0x800040b7, 0x00000073, {FaultCause::IllegalInstruction, {}, {}}},
    };
    Machine machine;
    for (const auto& test_case : cases) {
        // Keep nonzero RAM and registers across the fault to catch unintended writes or clearing.
        load_words(machine, {0x800040b7, 0x05500113, 0x0020a223, test_case.base_setup, test_case.word});
        retire(machine, 4);
        check_fault(machine, {StepStatus::Fault, 0x80000010, test_case.word, test_case.fault});
    }
}

} // namespace

int main()
{
    arithmetic_and_logic();
    conditional_branches();
    jumps_and_fetch();
    memory_operations();
    data_faults_and_illegal_words();
}

#include "../test_support.hpp"

#include <algorithm>
#include <string>

namespace {

using namespace riscsim;
using test::check;
using test::load_words;
using test::retire;

void check_image_error(const ImageResult& result, ImageError expected)
{
    const auto* error = std::get_if<ImageError>(&result);
    check(error && *error == expected && !image_error_message(error->code).empty(), "structured image error and message");
}

void formats_and_errors()
{
    constexpr std::string_view hex = "\t# head\r\n \t0X80ff7f01 # word\r\n\r\n 0x00100073\t";
    constexpr std::array<std::uint8_t, 8> binary{1, 0x7f, 0xff, 0x80, 0x73, 0, 0x10, 0};
    const auto hex_result = ProgramImage::from_hex(hex);
    const auto binary_result = ProgramImage::from_binary(binary);
    const auto* hex_image = std::get_if<ProgramImage>(&hex_result);
    const auto* bin_image = std::get_if<ProgramImage>(&binary_result);
    check(hex_image && bin_image && std::ranges::equal(hex_image->bytes(), binary)
          && std::ranges::equal(bin_image->bytes(), binary), "text and raw binary yield the same machine bytes");

    Machine machine;
    machine.load(*hex_image);
    const auto view = machine.inspect_instruction(text_base);
    check(view && view->word == 0x80ff7f01 && !view->decoded && !machine.terminal_result(),
          "invalid machine word can be loaded and inspected without execution");
    check(!machine.inspect_instruction(text_base + 1) && !machine.inspect_instruction(text_base + 8),
          "instruction inspection requires alignment and loaded bytes");
    check(machine.step() == StepResult{StepStatus::Fault, text_base, 0x80ff7f01,
                                       Fault{FaultCause::IllegalInstruction, {}, {}}}, "illegal word faults only on fetch");

    check_image_error(ProgramImage::from_hex({}), {ImageErrorCode::Empty, 0, {}});
    check_image_error(ProgramImage::from_hex("# test\n\t "), {ImageErrorCode::Empty, 9, {}});
    check_image_error(ProgramImage::from_binary({}), {ImageErrorCode::Empty, 0, {}});
    for (const auto bad_length : {1u, 2u, 3u, 5u, 7u}) {
        check_image_error(ProgramImage::from_binary(std::span{binary}.first(bad_length)),
                          {ImageErrorCode::PartialWord, bad_length, {}});
    }
    for (const std::string_view bad : {"1234567", "0x123456789", "1234567g", "1234 5678", "+1234567",
                                       "-1234567", "12345678 00100073", "80000000: 00100073", "0x 00100073"}) {
        check_image_error(ProgramImage::from_hex(bad), {ImageErrorCode::InvalidHexWord, bad.size(), 1});
    }
    const std::string_view invalid_line = "00100073\r\n# gap\n0123badg\n";
    check_image_error(ProgramImage::from_hex(invalid_line), {ImageErrorCode::InvalidHexWord, invalid_line.size(), 3});
    for (const std::string_view bad : {"00100073\r", "00100073\v", "\xef\xbb\xbf" "00100073", "# \xe9\n00100073"}) {
        check_image_error(ProgramImage::from_hex(bad), {ImageErrorCode::InvalidCharacter, bad.size(), 1});
    }
    const std::string_view nul_in_comment{"00100073 # \0", 12};
    check_image_error(ProgramImage::from_hex(nul_in_comment), {ImageErrorCode::InvalidCharacter, 12, 1});
}

void maximum_sizes()
{
    Machine machine;
    std::vector<std::uint8_t> raw(16384);
    raw[16380] = 0x73;
    raw[16382] = 0x10;
    check(!machine.load_binary(raw) && machine.program_size() == 16384, "accept exactly 16 KiB binary");
    const auto last = machine.inspect_instruction(0x80003ffc);
    check(last && last->word == 0x00100073 && !machine.inspect_instruction(0x80004000),
          "last text word loads without making data executable");
    raw.push_back(0);
    check_image_error(ProgramImage::from_binary(raw), {ImageErrorCode::ImageTooLarge, 16385, {}});
    check_image_error(ProgramImage::from_binary(std::span{raw}.first(16383)), {ImageErrorCode::PartialWord, 16383, {}});

    std::string hex = "# entry\n";
    for (unsigned index = 0; index < 4095; ++index) {
        hex += "00000013\n";
    }
    hex += "00100073\n";
    check(!machine.load_hex(hex) && machine.program_size() == 16384, "accept exactly 4096 hex words");
    retire(machine, 4095);
    check(machine.step() == StepResult{StepStatus::Halted, 0x80003ffc, 0x00100073, {}},
          "fetch and halt at the final text word of a maximum image");
    check(machine.snapshot().retired == 4095, "maximum image retires every word before EBREAK");
    hex += "00000013\n";
    check_image_error(ProgramImage::from_hex(hex), {ImageErrorCode::ImageTooLarge, hex.size(), 4098});

    std::string padded = "00100073\n#";
    padded.resize(262144, ' ');
    check(!machine.load_hex(padded) && machine.program_size() == 4, "accept exactly 256 KiB of hex source");
    padded.push_back(' ');
    check_image_error(ProgramImage::from_hex(padded), {ImageErrorCode::SourceTooLarge, 262145, {}});
}

void load_reset_and_halt()
{
    Machine machine;
    const Snapshot initial{};
    check(machine.snapshot() == initial && machine.program_size() == 0 && !machine.terminal_result(), "new machine state");
    check(machine.step() == StepResult{StepStatus::NoProgram, text_base, {}, {}} && !machine.terminal_result(),
          "empty machine cannot execute and does not become terminal");
    machine.reset();
    check(machine.snapshot() == initial, "reset with no loaded program");

    load_words(machine, {0x800040b7, 0x05500113, 0x0020a023, 0x00100073});
    retire(machine, 3);
    const auto ready_to_halt = machine.snapshot();
    std::array<std::uint8_t, 16> original_text{};
    check(machine.read_memory(text_base, original_text), "read original text before parse errors");
    const auto error = machine.load_hex("00100073\nmalformed\n");
    check(error && error->line == 2 && machine.snapshot() == ready_to_halt && !machine.terminal_result(),
          "a partially parsed hex load preserves live processor state");
    std::array<std::uint8_t, 4> ram{};
    check(machine.read_memory(data_base, ram) && ram == std::array<std::uint8_t, 4>{0x55, 0, 0, 0},
          "a failed image load preserves RAM writes");
    const StepResult halt{StepStatus::Halted, 0x8000000c, 0x00100073, {}};
    check(machine.step() == halt && machine.snapshot() == ready_to_halt && machine.terminal_result() == halt,
          "EBREAK halts without retiring or changing architectural state");
    check(machine.load_binary(std::array<std::uint8_t, 1>{0x73}) && machine.step() == halt
          && machine.snapshot() == ready_to_halt && machine.program_size() == 16, "failed binary load preserves the halt and image");
    std::array<std::uint8_t, 16> text_after_errors{};
    check(machine.read_memory(text_base, text_after_errors) && text_after_errors == original_text,
          "both failed loads preserve every byte of the original image");

    machine.reset();
    check(machine.snapshot() == initial && !machine.terminal_result() && machine.program_size() == 16,
          "reset restores PC, registers and retired count while keeping text");
    check(machine.read_memory(data_base, ram) && ram == std::array<std::uint8_t, 4>{}, "reset clears writable RAM");
    retire(machine, 3);
    check(machine.step() == halt && machine.snapshot() == ready_to_halt, "the same image can be executed after reset");

    load_words(machine, {0x00000000});
    check(machine.step().status == StepStatus::Fault, "establish terminal fault before reload");
    check(machine.load_hex("bad") && machine.terminal_result() && machine.terminal_result()->status == StepStatus::Fault,
          "failed load preserves a terminal fault");
    machine.reset();
    check(!machine.terminal_result() && machine.snapshot() == initial && machine.step().status == StepStatus::Fault,
          "reset clears a fault and retains its original image");
    check(!machine.load_binary(std::array<std::uint8_t, 4>{0x73, 0, 0x10, 0}), "reload a shorter valid image");
    check(machine.snapshot() == initial && !machine.terminal_result() && machine.program_size() == 4,
          "successful reload resets processor and clears fault");
    check(machine.read_memory(text_base + 4, ram) && ram == std::array<std::uint8_t, 4>{}
              && !machine.inspect_instruction(text_base + 4), "successful reload clears stale text and makes its padding nonexecutable");
    check(machine.step() == StepResult{StepStatus::Halted, text_base, 0x00100073, {}} && machine.snapshot() == initial,
          "single-word EBREAK image halts with zero retirements");
}

} // namespace

int main()
{
    formats_and_errors();
    maximum_sizes();
    load_reset_and_halt();
}

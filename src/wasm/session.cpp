#include "riscsim/debug_session.hpp"
#include "riscsim/disassembly.hpp"

#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <algorithm>
#include <limits>
#include <string>

namespace {

using namespace riscsim;
using emscripten::val;

const char* reason_name(DebugReason reason)
{
    switch (reason) {
    case DebugReason::NoProgram: return "no-program";
    case DebugReason::Ready: return "ready";
    case DebugReason::Stepped: return "stepped";
    case DebugReason::Running: return "running";
    case DebugReason::Breakpoint: return "breakpoint";
    case DebugReason::Halted: return "halted";
    case DebugReason::Fault: return "fault";
    case DebugReason::BudgetExhausted: return "budget-exhausted";
    case DebugReason::Paused: return "paused";
    case DebugReason::InvalidBudget: return "invalid-budget";
    }
    return "unknown";
}

const char* fault_name(FaultCause cause)
{
    switch (cause) {
    case FaultCause::IllegalInstruction: return "Illegal instruction";
    case FaultCause::InstructionAddressMisaligned: return "Misaligned instruction address";
    case FaultCause::InstructionAccessFault: return "Instruction access fault";
    case FaultCause::LoadAddressMisaligned: return "Misaligned load address";
    case FaultCause::LoadAccessFault: return "Load access fault";
    case FaultCause::StoreAddressMisaligned: return "Misaligned store address";
    case FaultCause::StoreAccessFault: return "Store access fault";
    }
    return "Unknown guest fault";
}

std::string breakpoint_status(BreakpointStatus status)
{
    switch (status) {
    case BreakpointStatus::Added: return "added";
    case BreakpointStatus::AlreadyPresent: return "already-present";
    case BreakpointStatus::Removed: return "removed";
    case BreakpointStatus::NotFound: return "not-found";
    case BreakpointStatus::InvalidAddress: return "invalid-address";
    }
    return "unknown";
}

val limits()
{
    auto result = val::object();
    result.set("textBase", text_base);
    result.set("dataBase", data_base);
    result.set("memoryEnd", memory_end);
    result.set("maxHexBytes", max_hex_source_bytes);
    result.set("maxBinaryBytes", text_capacity);
    result.set("defaultBudget", std::to_string(default_run_budget));
    result.set("maxBudget", std::to_string(std::numeric_limits<std::uint64_t>::max()));
    return result;
}

class BrowserSession {
public:
    val load(const val& source, bool binary)
    {
        const auto size = source["length"].as<std::size_t>();
        const auto limit = binary ? text_capacity : max_hex_source_bytes;
        if (size > limit) {
            const auto code = binary ? ImageErrorCode::ImageTooLarge : ImageErrorCode::SourceTooLarge;
            return image_error({code, size, {}});
        }
        // Keep the original bytes, including any invalid text or embedded NUL.
        std::vector<std::uint8_t> bytes(size);
        if (size != 0) {
            val(emscripten::typed_memory_view(size, bytes.data())).call<void>("set", source);
        }
        const auto* text = bytes.empty() ? "" : reinterpret_cast<const char*>(bytes.data());
        const auto error = binary ? session_.load_binary(bytes)
                                  : session_.load_hex(std::string_view{text, size});
        return error ? image_error(*error) : val::null();
    }

    void reset() noexcept { session_.reset(); }
    void step() noexcept { static_cast<void>(session_.step()); }
    void pause() noexcept { static_cast<void>(session_.pause()); }
    bool begin_run(std::uint64_t budget) noexcept
    {
        return session_.begin_run(budget).reason == DebugReason::Running;
    }
    bool run_slice(std::uint32_t count) noexcept
    {
        return session_.run_slice(count).reason == DebugReason::Running;
    }
    std::string add_breakpoint(std::uint32_t address)
    {
        return breakpoint_status(session_.add_breakpoint(address));
    }
    std::string remove_breakpoint(std::uint32_t address)
    {
        return breakpoint_status(session_.remove_breakpoint(address));
    }

    val snapshot(std::uint32_t memory_address, std::uint32_t memory_count) const
    {
        const auto state = session_.snapshot();
        const auto stop = session_.last_result();
        auto result = val::object();
        result.set("pc", state.pc);
        result.set("retired", std::to_string(state.retired));
        result.set("reason", std::string{reason_name(stop.reason)});
        result.set("registers", val::array(state.registers.begin(), state.registers.end()));
        const auto breakpoints = session_.breakpoints();
        result.set("breakpoints", val::array(breakpoints.begin(), breakpoints.end()));
        result.set("fault", stop.instruction && stop.instruction->fault
            ? fault_result(*stop.instruction) : val::null());
        result.set("instructions", instructions(state.pc));
        result.set("memoryAddress", memory_address);
        const auto memory = session_.inspect_memory(memory_address, memory_count);
        const auto* bytes = std::get_if<std::vector<std::uint8_t>>(&memory);
        result.set("memory", bytes ? val::array(bytes->begin(), bytes->end()) : val::null());
        return result;
    }

private:
    static val image_error(const ImageError& error)
    {
        auto result = val::object();
        result.set("code", static_cast<int>(error.code));
        result.set("message", std::string{image_error_message(error.code)});
        result.set("inputBytes", error.input_bytes);
        result.set("line", error.line ? val(*error.line) : val::null());
        return result;
    }

    static val fault_result(const StepResult& step)
    {
        const auto& fault = *step.fault;
        auto result = val::object();
        result.set("cause", std::string{fault_name(fault.cause)});
        result.set("pc", step.pc);
        result.set("word", step.word ? val(*step.word) : val::null());
        result.set("address", fault.address ? val(*fault.address) : val::null());
        result.set("width", fault.width ? val(*fault.width) : val::null());
        return result;
    }

    val instructions(std::uint32_t pc) const
    {
        auto rows = val::array();
        const auto words = static_cast<std::uint32_t>(session_.program_size() / 4);
        if (words == 0) {
            return rows;
        }
        constexpr std::uint32_t window = 8;
        constexpr std::uint32_t preceding_words = 3;
        const auto index = (std::max(pc, text_base) - text_base) / 4;
        const auto first = std::min(std::max(index, preceding_words) - preceding_words,
                                    words - std::min(words, window));
        const auto inspected = session_.inspect_instructions(text_base + first * 4, window);
        if (const auto* instructions = std::get_if<std::vector<InstructionAt>>(&inspected)) {
            for (const auto& [address, instruction] : *instructions) {
                auto row = val::object();
                row.set("address", address);
                row.set("word", instruction.word);
                row.set("text", disassemble(instruction, address));
                rows.call<void>("push", row);
            }
        }
        return rows;
    }

    DebugSession session_;
};

} // namespace

EMSCRIPTEN_BINDINGS(riscsim_session)
{
    emscripten::function("limits", &limits);
    emscripten::class_<BrowserSession>("BrowserSession")
        .constructor<>()
        .function("load", &BrowserSession::load)
        .function("reset", &BrowserSession::reset)
        .function("step", &BrowserSession::step)
        .function("pause", &BrowserSession::pause)
        .function("beginRun", &BrowserSession::begin_run)
        .function("runSlice", &BrowserSession::run_slice)
        .function("addBreakpoint", &BrowserSession::add_breakpoint)
        .function("removeBreakpoint", &BrowserSession::remove_breakpoint)
        .function("snapshot", &BrowserSession::snapshot);
}

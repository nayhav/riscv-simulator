#ifndef RISCSIM_TEST_SUPPORT_HPP
#define RISCSIM_TEST_SUPPORT_HPP

#include "riscsim/machine.hpp"

#include <cstdlib>
#include <initializer_list>
#include <iostream>
#include <source_location>
#include <vector>

namespace test {

inline void check(bool condition, std::string_view message,
                  std::source_location location = std::source_location::current())
{
    if (!condition) {
        std::cerr << location.file_name() << ':' << location.line() << ": " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

inline std::vector<std::uint8_t> bytes_for(std::initializer_list<std::uint32_t> words)
{
    std::vector<std::uint8_t> bytes;
    bytes.reserve(words.size() * 4);
    for (const auto word : words) {
        bytes.push_back(static_cast<std::uint8_t>(word));
        bytes.push_back(static_cast<std::uint8_t>(word >> 8));
        bytes.push_back(static_cast<std::uint8_t>(word >> 16));
        bytes.push_back(static_cast<std::uint8_t>(word >> 24));
    }
    return bytes;
}

inline void load_words(riscsim::Machine& machine, std::initializer_list<std::uint32_t> words)
{
    check(!machine.load_binary(bytes_for(words)), "load test machine words");
}

inline void retire(riscsim::Machine& machine, unsigned count)
{
    for (unsigned index = 0; index < count; ++index) {
        check(machine.step().status == riscsim::StepStatus::Retired, "expected one retired instruction");
    }
}

} // namespace test

#endif

#include "riscsim/word.hpp"

#include <array>
#include <iostream>

int main()
{
    constexpr std::array<std::uint8_t, 4> bytes{0x01, 0x7f, 0xff, 0x80};
    const auto word = riscsim::read_little_endian_word(bytes);
    if (word != 0x80ff7f01u) {
        std::cerr << "Expected little-endian word 0x80ff7f01, got 0x" << std::hex << word << '\n';
        return 1;
    }
    return 0;
}

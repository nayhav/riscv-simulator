#include "riscsim/word.hpp"

namespace riscsim {

std::uint32_t read_little_endian_word(std::span<const std::uint8_t, 4> bytes) noexcept
{
    return static_cast<std::uint32_t>(bytes[0])
        | (static_cast<std::uint32_t>(bytes[1]) << 8)
        | (static_cast<std::uint32_t>(bytes[2]) << 16)
        | (static_cast<std::uint32_t>(bytes[3]) << 24);
}

} // namespace riscsim

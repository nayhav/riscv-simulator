#ifndef RISCSIM_WORD_HPP
#define RISCSIM_WORD_HPP

#include <cstdint>
#include <span>

namespace riscsim {

[[nodiscard]] std::uint32_t read_little_endian_word(
    std::span<const std::uint8_t, 4> bytes) noexcept;

} // namespace riscsim

#endif

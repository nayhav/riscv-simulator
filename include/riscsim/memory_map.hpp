#ifndef RISCSIM_MEMORY_MAP_HPP
#define RISCSIM_MEMORY_MAP_HPP

#include <cstddef>
#include <cstdint>

namespace riscsim {

inline constexpr std::uint32_t text_base = 0x80000000u;
inline constexpr std::uint32_t data_base = 0x80004000u;
inline constexpr std::uint32_t memory_end = 0x80010000u; // Exclusive.
inline constexpr std::size_t text_capacity = data_base - text_base;
inline constexpr std::size_t data_capacity = memory_end - data_base;

} // namespace riscsim

#endif

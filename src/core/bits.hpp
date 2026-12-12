#ifndef RISCSIM_CORE_BITS_HPP
#define RISCSIM_CORE_BITS_HPP

#include <cstdint>

namespace riscsim::detail {

// The input contains only the low `width` bits of the source value.
constexpr std::uint32_t sign_extend(std::uint32_t value, unsigned width) noexcept
{
    const auto sign = std::uint32_t{1} << (width - 1);
    return (value ^ sign) - sign;
}

} // namespace riscsim::detail

#endif

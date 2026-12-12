#ifndef RISCSIM_PROGRAM_IMAGE_HPP
#define RISCSIM_PROGRAM_IMAGE_HPP

#include "riscsim/memory_map.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <variant>

namespace riscsim {

inline constexpr std::size_t max_hex_source_bytes = 256u * 1024u;

enum class ImageErrorCode {
    Empty,
    SourceTooLarge,
    ImageTooLarge,
    PartialWord,
    InvalidCharacter,
    InvalidHexWord,
};

struct ImageError {
    ImageErrorCode code;
    std::size_t input_bytes;
    std::optional<std::size_t> line; // One-based when the error is on a hex line.

    bool operator==(const ImageError&) const = default;
};

[[nodiscard]] std::string_view image_error_message(ImageErrorCode code) noexcept;

class ProgramImage;
using ImageResult = std::variant<ProgramImage, ImageError>;

class ProgramImage {
public:
    [[nodiscard]] static ImageResult from_hex(std::string_view source) noexcept;
    [[nodiscard]] static ImageResult from_binary(std::span<const std::uint8_t> source) noexcept;
    [[nodiscard]] std::span<const std::uint8_t> bytes() const noexcept;

private:
    ProgramImage() = default;

    std::array<std::uint8_t, text_capacity> bytes_{};
    std::size_t size_{};
};

} // namespace riscsim

#endif

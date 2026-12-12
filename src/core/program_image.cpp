#include "riscsim/program_image.hpp"

#include <algorithm>
#include <charconv>

namespace riscsim {

std::string_view image_error_message(ImageErrorCode code) noexcept
{
    switch (code) {
    case ImageErrorCode::Empty: return "The image must contain at least one instruction word";
    case ImageErrorCode::SourceTooLarge: return "Hex source exceeds 256 KiB";
    case ImageErrorCode::ImageTooLarge: return "The image exceeds 4096 instruction words (16 KiB)";
    case ImageErrorCode::PartialWord: return "Binary length must be a multiple of four bytes";
    case ImageErrorCode::InvalidCharacter: return "Expected ASCII text with LF or CRLF line endings";
    case ImageErrorCode::InvalidHexWord: return "Expected one eight-digit hex word, optionally prefixed by 0x";
    }
    return "Invalid program image";
}

ImageResult ProgramImage::from_hex(std::string_view source) noexcept
{
    const auto input_bytes = source.size();
    if (input_bytes > max_hex_source_bytes) {
        return ImageError{ImageErrorCode::SourceTooLarge, input_bytes, std::nullopt};
    }

    ProgramImage image;
    for (std::size_t line_number = 1; !source.empty(); ++line_number) {
        const auto newline = source.find('\n');
        auto line = source.substr(0, newline);
        if (newline != std::string_view::npos && line.ends_with('\r')) {
            line.remove_suffix(1);
        }
        source.remove_prefix(newline == std::string_view::npos ? source.size() : newline + 1);

        for (const auto character : line) {
            if (character != '\t' && (character < ' ' || character > '~')) {
                return ImageError{ImageErrorCode::InvalidCharacter, input_bytes, line_number};
            }
        }
        line = line.substr(0, line.find('#'));
        const auto first = line.find_first_not_of(" \t");
        if (first == std::string_view::npos) {
            continue;
        }
        line = line.substr(first, line.find_last_not_of(" \t") - first + 1);
        if (line.starts_with("0x") || line.starts_with("0X")) {
            line.remove_prefix(2);
        }
        if (line.size() != 8) {
            return ImageError{ImageErrorCode::InvalidHexWord, input_bytes, line_number};
        }

        std::uint32_t word{};
        const auto end = line.data() + line.size();
        const auto parsed = std::from_chars(line.data(), end, word, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != end) {
            return ImageError{ImageErrorCode::InvalidHexWord, input_bytes, line_number};
        }
        if (image.size_ == text_capacity) {
            return ImageError{ImageErrorCode::ImageTooLarge, input_bytes, line_number};
        }
        for (unsigned shift = 0; shift < 32; shift += 8) {
            image.bytes_[image.size_++] = static_cast<std::uint8_t>(word >> shift);
        }
    }
    if (image.size_ == 0) {
        return ImageError{ImageErrorCode::Empty, input_bytes, std::nullopt};
    }
    return image;
}

ImageResult ProgramImage::from_binary(std::span<const std::uint8_t> source) noexcept
{
    if (source.empty()) {
        return ImageError{ImageErrorCode::Empty, 0, std::nullopt};
    }
    if (source.size() > text_capacity) {
        return ImageError{ImageErrorCode::ImageTooLarge, source.size(), std::nullopt};
    }
    if (source.size() % 4 != 0) {
        return ImageError{ImageErrorCode::PartialWord, source.size(), std::nullopt};
    }

    ProgramImage image;
    std::copy(source.begin(), source.end(), image.bytes_.begin());
    image.size_ = source.size();
    return image;
}

std::span<const std::uint8_t> ProgramImage::bytes() const noexcept
{
    return {bytes_.data(), size_};
}

} // namespace riscsim

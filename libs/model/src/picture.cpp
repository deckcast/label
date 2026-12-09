// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

#include <label/model/picture.hpp>

#include <cstdint>

namespace label {

namespace {

/// Gives the byte at an offset as a number.
std::uint32_t at(std::span<const std::byte> d, std::size_t i) noexcept {
    return std::to_integer<std::uint32_t>(d[i]);
}

/// Reads a big-endian 16-bit number.
std::uint32_t be16(std::span<const std::byte> d, std::size_t i) noexcept {
    return (at(d, i) << 8) | at(d, i + 1);
}

/// Reads a big-endian 32-bit number.
std::uint32_t be32(std::span<const std::byte> d, std::size_t i) noexcept {
    return (be16(d, i) << 16) | be16(d, i + 2);
}

/// Reads a little-endian 16-bit number.
std::uint32_t le16(std::span<const std::byte> d, std::size_t i) noexcept {
    return at(d, i) | (at(d, i + 1) << 8);
}

/// Reads a little-endian 32-bit number.
std::uint32_t le32(std::span<const std::byte> d, std::size_t i) noexcept {
    return le16(d, i) | (le16(d, i + 2) << 16);
}

/// Tells if the data starts with the bytes of a text at an offset.
bool starts(std::span<const std::byte> d, std::size_t offset, const char* magic, std::size_t n) noexcept {
    if (d.size() < offset + n) {
        return false;
    }
    for (std::size_t i = 0; i < n; ++i) {
        if (at(d, offset + i) != static_cast<unsigned char>(magic[i])) {
            return false;
        }
    }
    return true;
}

/// Finds the size in the start-of-frame segment of a JPEG file.
PictureInfo inspect_jpeg(std::span<const std::byte> d) noexcept {
    PictureInfo info{"JPEG", 0, 0};
    std::size_t i = 2;
    while (i + 4 <= d.size()) {
        if (at(d, i) != 0xFF) {
            ++i;
            continue;
        }
        const std::uint32_t marker = at(d, i + 1);
        if (marker == 0xFF) {
            ++i;
            continue;
        }
        if (marker == 0xD8 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) {
            i += 2;
            continue;
        }
        const std::uint32_t length = be16(d, i + 2);
        const bool sof = marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC;
        if (sof && i + 9 <= d.size()) {
            info.height = static_cast<int>(be16(d, i + 5));
            info.width = static_cast<int>(be16(d, i + 7));
            return info;
        }
        if (length < 2) {
            break;
        }
        i += 2 + length;
    }
    return info;
}

}  // namespace

/// Reads the image format and size from the header bytes.
std::optional<PictureInfo> inspect_picture(std::span<const std::byte> d) noexcept {
    if (starts(d, 0, "\x89PNG\r\n\x1a\n", 8)) {
        PictureInfo info{"PNG", 0, 0};
        if (d.size() >= 24 && starts(d, 12, "IHDR", 4)) {
            info.width = static_cast<int>(be32(d, 16));
            info.height = static_cast<int>(be32(d, 20));
        }
        return info;
    }
    if (d.size() >= 3 && at(d, 0) == 0xFF && at(d, 1) == 0xD8 && at(d, 2) == 0xFF) {
        return inspect_jpeg(d);
    }
    if (starts(d, 0, "GIF87a", 6) || starts(d, 0, "GIF89a", 6)) {
        PictureInfo info{"GIF", 0, 0};
        if (d.size() >= 10) {
            info.width = static_cast<int>(le16(d, 6));
            info.height = static_cast<int>(le16(d, 8));
        }
        return info;
    }
    if (starts(d, 0, "BM", 2)) {
        PictureInfo info{"BMP", 0, 0};
        if (d.size() >= 26) {
            info.width = static_cast<int>(le32(d, 18));
            info.height = static_cast<int>(le32(d, 22));
            if (info.height < 0) {
                info.height = -info.height;
            }
        }
        return info;
    }
    if (starts(d, 0, "RIFF", 4) && starts(d, 8, "WEBP", 4)) {
        PictureInfo info{"WEBP", 0, 0};
        if (starts(d, 12, "VP8X", 4) && d.size() >= 30) {
            info.width = static_cast<int>((at(d, 24) | (at(d, 25) << 8) | (at(d, 26) << 16)) + 1);
            info.height = static_cast<int>((at(d, 27) | (at(d, 28) << 8) | (at(d, 29) << 16)) + 1);
        } else if (starts(d, 12, "VP8 ", 4) && d.size() >= 30) {
            info.width = static_cast<int>(le16(d, 26) & 0x3FFF);
            info.height = static_cast<int>(le16(d, 28) & 0x3FFF);
        } else if (starts(d, 12, "VP8L", 4) && d.size() >= 25) {
            const std::uint32_t bits = le32(d, 21);
            info.width = static_cast<int>((bits & 0x3FFF) + 1);
            info.height = static_cast<int>(((bits >> 14) & 0x3FFF) + 1);
        }
        return info;
    }
    return std::nullopt;
}

/// Describes a picture in a few words.
std::string describe_picture(std::span<const std::byte> data) {
    const auto info = inspect_picture(data);
    std::string out = info ? info->format : std::string("Unknown format");
    if (info && info->width > 0 && info->height > 0) {
        out += ", " + std::to_string(info->width) + " x " + std::to_string(info->height);
    }
    const std::size_t kb = (data.size() + 512) / 1024;
    out += ", " + (kb >= 1024 ? std::to_string(kb / 1024) + " MB" : std::to_string(kb) + " KB");
    return out;
}

}  // namespace label

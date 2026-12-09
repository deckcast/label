// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// Facts about an attached picture, read from the first bytes of the image file: the format and the size in
/// pixels. The image is not decoded.

#include <cstddef>
#include <optional>
#include <span>
#include <string>

namespace label {

/// The format and the size of an image file.
struct PictureInfo {
    std::string format;  ///< "JPEG", "PNG", "GIF", "BMP" or "WEBP".
    int width{0};        ///< The width in pixels. 0 when the header does not give it.
    int height{0};       ///< The height in pixels. 0 when the header does not give it.
};

/// Reads the format and the size of an image from its bytes. Gives no value when the format is not known.
[[nodiscard]] std::optional<PictureInfo> inspect_picture(std::span<const std::byte> data) noexcept;

/// Gives a short description of a picture for the tag panel, for example "JPEG, 500 x 500, 48 KB".
[[nodiscard]] std::string describe_picture(std::span<const std::byte> data);

}  // namespace label

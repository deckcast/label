// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// Text helpers of the model library: trimming, case mapping and UTF-8 code points. Private to the library.

#include <label/model/types.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace label {

/// Removes spaces, tabs and line breaks from both ends of a text.
[[nodiscard]] std::string_view trim(std::string_view text) noexcept;

/// Gives the text with the ASCII letters in upper case. Other bytes stay.
[[nodiscard]] std::string to_upper_ascii(std::string_view text);

/// Tells if a text ends with a suffix, without regard to ASCII case.
[[nodiscard]] bool ends_with_ignore_case(std::string_view text, std::string_view suffix) noexcept;

/// Tells if two texts are equal, without regard to ASCII case.
[[nodiscard]] bool equals_ignore_case(std::string_view a, std::string_view b) noexcept;

/// Parses a decimal number with an optional sign and an optional point, for example "-6.5". The point is the
/// decimal separator in all locales. Gives no value when the text has other characters.
[[nodiscard]] std::optional<f64> parse_decimal(std::string_view text) noexcept;

/// Reads one code point from UTF-8 text at a byte offset and moves the offset past it. A byte that is not
/// valid UTF-8 gives U+FFFD and moves one byte.
[[nodiscard]] char32_t next_code_point(std::string_view text, usize& offset) noexcept;

/// Appends a code point to a text as UTF-8.
void append_utf8(std::string& out, char32_t cp);

/// Gives the number of code points in UTF-8 text.
[[nodiscard]] usize code_point_count(std::string_view text) noexcept;

/// Gives the byte offset of a code point index in UTF-8 text, or the text size when the index is past the end.
[[nodiscard]] usize byte_offset_of(std::string_view text, usize code_points) noexcept;

/// Gives the upper-case form of a code point. It maps ASCII, Latin-1, Latin Extended-A, Greek and Cyrillic.
[[nodiscard]] char32_t upper_code_point(char32_t cp) noexcept;

/// Gives the lower-case form of a code point. It maps ASCII, Latin-1, Latin Extended-A, Greek and Cyrillic.
[[nodiscard]] char32_t lower_code_point(char32_t cp) noexcept;

/// Gives the text in upper case (see upper_code_point).
[[nodiscard]] std::string to_upper(std::string_view text);

/// Gives the text in lower case (see lower_code_point).
[[nodiscard]] std::string to_lower(std::string_view text);

/// Gives the text with the first letter of each word in upper case and the other letters in lower case. A word
/// starts after a space, a hyphen, a slash, an opening bracket or a quotation mark, or at the start.
[[nodiscard]] std::string to_title_case(std::string_view text);

}  // namespace label

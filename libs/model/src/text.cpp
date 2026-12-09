// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

#include "text.hpp"

namespace label {

namespace {

/// Tells if a byte is a space character for trim().
bool is_space(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

/// Gives the ASCII upper case of a byte.
char upper_ascii(char c) noexcept {
    return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
}

/// Tells if a code point starts a new word after it, for to_title_case().
bool is_word_break(char32_t cp) noexcept {
    return cp == U' ' || cp == U'-' || cp == U'/' || cp == U'(' || cp == U'[' || cp == U'{' || cp == U'"' ||
           cp == U'\t' || cp == U'“' || cp == U'.' || cp == U'_';
}

}  // namespace

/// Removes white space from both ends.
std::string_view trim(std::string_view text) noexcept {
    while (!text.empty() && is_space(text.front())) {
        text.remove_prefix(1);
    }
    while (!text.empty() && is_space(text.back())) {
        text.remove_suffix(1);
    }
    return text;
}

/// Upper-cases ASCII letters.
std::string to_upper_ascii(std::string_view text) {
    std::string out(text);
    for (char& c : out) {
        c = upper_ascii(c);
    }
    return out;
}

/// Compares the end of a text without ASCII case.
bool ends_with_ignore_case(std::string_view text, std::string_view suffix) noexcept {
    return text.size() >= suffix.size() && equals_ignore_case(text.substr(text.size() - suffix.size()), suffix);
}

/// Compares two texts without ASCII case.
bool equals_ignore_case(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (upper_ascii(a[i]) != upper_ascii(b[i])) {
            return false;
        }
    }
    return true;
}

/// Parses [sign] digits [. digits] without the locale.
std::optional<double> parse_decimal(std::string_view text) noexcept {
    if (text.empty()) {
        return std::nullopt;
    }
    std::size_t i = 0;
    bool negative = false;
    if (text[0] == '+' || text[0] == '-') {
        negative = text[0] == '-';
        ++i;
    }
    double value = 0.0;
    double scale = 1.0;
    bool digits = false;
    bool point = false;
    for (; i < text.size(); ++i) {
        const char c = text[i];
        if (c >= '0' && c <= '9') {
            digits = true;
            if (point) {
                scale /= 10.0;
                value += (c - '0') * scale;
            } else {
                value = value * 10.0 + (c - '0');
            }
        } else if (c == '.' && !point) {
            point = true;
        } else {
            return std::nullopt;
        }
    }
    if (!digits) {
        return std::nullopt;
    }
    return negative ? -value : value;
}

/// Decodes one UTF-8 code point.
char32_t next_code_point(std::string_view text, std::size_t& offset) noexcept {
    const auto byte = [&](std::size_t i) { return static_cast<unsigned char>(text[i]); };
    const unsigned char lead = byte(offset);
    std::size_t length = 0;
    char32_t cp = 0;
    if (lead < 0x80) {
        ++offset;
        return lead;
    }
    if ((lead & 0xE0) == 0xC0) {
        length = 2;
        cp = lead & 0x1Fu;
    } else if ((lead & 0xF0) == 0xE0) {
        length = 3;
        cp = lead & 0x0Fu;
    } else if ((lead & 0xF8) == 0xF0) {
        length = 4;
        cp = lead & 0x07u;
    } else {
        ++offset;
        return U'�';
    }
    if (offset + length > text.size()) {
        ++offset;
        return U'�';
    }
    for (std::size_t i = 1; i < length; ++i) {
        const unsigned char b = byte(offset + i);
        if ((b & 0xC0) != 0x80) {
            ++offset;
            return U'�';
        }
        cp = (cp << 6) | (b & 0x3Fu);
    }
    offset += length;
    return cp;
}

/// Encodes one code point as UTF-8.
void append_utf8(std::string& out, char32_t cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

/// Counts the code points.
std::size_t code_point_count(std::string_view text) noexcept {
    std::size_t count = 0;
    for (std::size_t i = 0; i < text.size();) {
        (void)next_code_point(text, i);
        ++count;
    }
    return count;
}

/// Finds the byte offset of a code point index.
std::size_t byte_offset_of(std::string_view text, std::size_t code_points) noexcept {
    std::size_t i = 0;
    for (std::size_t n = 0; n < code_points && i < text.size(); ++n) {
        (void)next_code_point(text, i);
    }
    return i;
}

/// Maps a code point to upper case.
char32_t upper_code_point(char32_t cp) noexcept {
    if (cp >= U'a' && cp <= U'z') {
        return cp - 32;
    }
    if (cp < 0x80) {
        return cp;
    }
    if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) {
        return cp - 32;
    }
    if (cp == 0xFF) {
        return 0x178;
    }
    if (cp >= 0x100 && cp <= 0x17F) {
        // Latin Extended-A: most pairs are even (upper) and odd (lower). From U+0139 to U+0148 and from U+0179
        // to U+017E, the pairs are odd (upper) and even (lower).
        const bool odd_upper = (cp >= 0x139 && cp <= 0x148) || (cp >= 0x179 && cp <= 0x17E);
        if (cp == 0x131 || cp == 0x138 || cp == 0x149 || cp == 0x17F) {
            return cp;
        }
        if (odd_upper) {
            return (cp % 2 == 0) ? cp - 1 : cp;
        }
        return (cp % 2 == 1) ? cp - 1 : cp;
    }
    if (cp >= 0x3B1 && cp <= 0x3C9 && cp != 0x3C2) {
        return cp - 32;
    }
    if (cp >= 0x430 && cp <= 0x44F) {
        return cp - 32;
    }
    if (cp >= 0x450 && cp <= 0x45F) {
        return cp - 80;
    }
    return cp;
}

/// Maps a code point to lower case.
char32_t lower_code_point(char32_t cp) noexcept {
    if (cp >= U'A' && cp <= U'Z') {
        return cp + 32;
    }
    if (cp < 0x80) {
        return cp;
    }
    if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) {
        return cp + 32;
    }
    if (cp == 0x178) {
        return 0xFF;
    }
    if (cp >= 0x100 && cp <= 0x17F) {
        const bool odd_upper = (cp >= 0x139 && cp <= 0x148) || (cp >= 0x179 && cp <= 0x17E);
        if (cp == 0x130 || cp == 0x131 || cp == 0x138 || cp == 0x149 || cp == 0x17F) {
            return cp;
        }
        if (odd_upper) {
            return (cp % 2 == 1) ? cp + 1 : cp;
        }
        return (cp % 2 == 0) ? cp + 1 : cp;
    }
    if (cp >= 0x391 && cp <= 0x3A9 && cp != 0x3A2) {
        return cp + 32;
    }
    if (cp >= 0x410 && cp <= 0x42F) {
        return cp + 32;
    }
    if (cp >= 0x400 && cp <= 0x40F) {
        return cp + 80;
    }
    return cp;
}

/// Upper-cases a UTF-8 text.
std::string to_upper(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        append_utf8(out, upper_code_point(next_code_point(text, i)));
    }
    return out;
}

/// Lower-cases a UTF-8 text.
std::string to_lower(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        append_utf8(out, lower_code_point(next_code_point(text, i)));
    }
    return out;
}

/// Capitalises the first letter of each word.
std::string to_title_case(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    bool start = true;
    for (std::size_t i = 0; i < text.size();) {
        const char32_t cp = next_code_point(text, i);
        append_utf8(out, start ? upper_code_point(cp) : lower_code_point(cp));
        start = is_word_break(cp);
    }
    return out;
}

}  // namespace label

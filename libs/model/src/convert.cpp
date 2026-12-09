// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

#include <label/model/convert.hpp>

#include <label/model/fields.hpp>

#include <algorithm>

namespace label {

namespace {

/// Tells if a byte is not permitted in a file name.
bool is_forbidden(char c) noexcept {
    const auto u = static_cast<unsigned char>(c);
    return u < 0x20 || c == '\\' || c == '/' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' ||
           c == '|';
}

/// Gives the last n components of a path with "/" separators.
std::string_view last_components(std::string_view path, std::size_t n) {
    std::size_t start = path.size();
    for (std::size_t found = 0; found < n; ++found) {
        const std::size_t slash = start == 0 ? std::string_view::npos : path.rfind('/', start - 1);
        if (slash == std::string_view::npos) {
            return path;
        }
        start = slash;
    }
    return path.substr(start + 1);
}

}  // namespace

/// Replaces characters that file systems do not accept.
std::string safe_file_name(std::string_view name) {
    std::string out;
    out.reserve(name.size());
    for (char c : name) {
        out += is_forbidden(c) ? '_' : c;
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) {
        out.pop_back();
    }
    return out.empty() ? std::string("_") : out;
}

/// Compiles a file-name pattern.
dc::Result<FileNamePattern> FileNamePattern::compile(std::string_view pattern) {
    FileNamePattern p;
    p.text_ = std::string(pattern);
    bool has_field = false;
    std::size_t pos = 0;
    while (pos < pattern.size()) {
        if (pattern[pos] == '%') {
            const std::size_t end = pattern.find('%', pos + 1);
            if (end == std::string_view::npos) {
                return dc::fail(dc::ErrorCode::parse,
                                "A % is not closed at character " + std::to_string(pos + 1) + ".");
            }
            const std::string_view name = pattern.substr(pos + 1, end - pos - 1);
            if (name.empty()) {
                return dc::fail(dc::ErrorCode::parse,
                                "A field has no name at character " + std::to_string(pos + 1) + ".");
            }
            if (!p.parts_.empty() && p.parts_.back().field) {
                return dc::fail(dc::ErrorCode::parse,
                                "Two fields need text between them at character " + std::to_string(pos + 1) + ".");
            }
            p.parts_.push_back({true, canonical_field(name)});
            has_field = true;
            pos = end + 1;
        } else {
            std::string literal;
            while (pos < pattern.size() && pattern[pos] != '%') {
                const char c = pattern[pos++];
                literal += c == '\\' ? '/' : c;
            }
            p.components_ += static_cast<std::size_t>(std::count(literal.begin(), literal.end(), '/'));
            p.parts_.push_back({false, std::move(literal)});
        }
    }
    if (!has_field) {
        return dc::fail(dc::ErrorCode::parse, "The pattern needs at least one field, for example %title%.");
    }
    return p;
}

/// Reads tag values from a path.
dc::Result<std::vector<std::pair<std::string, std::string>>> FileNamePattern::match(std::string_view path) const {
    std::string normalized(path);
    std::replace(normalized.begin(), normalized.end(), '\\', '/');
    const std::string_view text = last_components(normalized, components_);

    std::vector<std::pair<std::string, std::string>> values;
    std::size_t pos = 0;
    for (std::size_t i = 0; i < parts_.size(); ++i) {
        const Part& part = parts_[i];
        if (!part.field) {
            if (text.substr(pos, part.text.size()) != part.text) {
                return dc::fail(dc::ErrorCode::not_found, "The name does not match the pattern.");
            }
            pos += part.text.size();
            continue;
        }
        std::size_t end = text.size();
        if (i + 1 < parts_.size()) {
            end = text.find(parts_[i + 1].text, pos);
            if (end == std::string_view::npos) {
                return dc::fail(dc::ErrorCode::not_found, "The name does not match the pattern.");
            }
        }
        if (part.text != "DUMMY") {
            values.emplace_back(part.text, std::string(text.substr(pos, end - pos)));
        }
        pos = end;
    }
    if (pos != text.size()) {
        return dc::fail(dc::ErrorCode::not_found, "The name does not match the pattern.");
    }
    return values;
}

}  // namespace label

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// Conversions between file names and tags: safe file names from text, and tag values from file names.

#include <deckcast/base/result.hpp>

#include <label/model/types.hpp>

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace label {

/// Gives a file name that all supported systems accept. The characters \ / : * ? " < > | and the control
/// characters become "_". Spaces and points at the end are removed, because Windows does not keep them. An
/// empty result becomes "_".
[[nodiscard]] std::string safe_file_name(std::string_view name);

/// A compiled pattern that reads tag values from a file name, for example "%artist% - %title%".
///
/// Each field takes the text up to the first place where the literal text after it occurs. The last field
/// takes the rest. `%dummy%` matches text and ignores it. A pattern with "/" or "\" matches folders too: the
/// pattern "%artist%/%album%/%track% - %title%" reads the last two folder names and the file name.
class FileNamePattern {
public:
    /// Compiles a pattern. Fails with ErrorCode::parse when a % is not closed, when the pattern has no field,
    /// or when two fields have no text between them.
    [[nodiscard]] static dc::Result<FileNamePattern> compile(std::string_view pattern);

    /// Reads the values from a path without its extension, with "/" between the folders. Only the last
    /// components are used, as many as the pattern has. Gives the canonical field names and the values, in
    /// pattern order, or ErrorCode::not_found when the text does not match the pattern.
    [[nodiscard]] dc::Result<std::vector<std::pair<std::string, std::string>>> match(std::string_view path) const;

    /// Gives the pattern text.
    [[nodiscard]] const std::string& text() const noexcept { return text_; }

private:
    struct Part {
        bool field{false};  ///< True for a field, false for literal text.
        std::string text;   ///< The canonical field name, or the literal text.
    };

    std::string text_;
    std::vector<Part> parts_;
    usize components_{1};
};

}  // namespace label

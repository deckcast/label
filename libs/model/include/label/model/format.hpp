// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// Format strings: templates such as "%artist% - %title%" that make text from the tags of a file. Label uses
/// them for file names, columns and exports.
///
/// Syntax:
/// - `%name%` gives the value of a field. The name does not depend on case. Names that start with "_" give
///   file data: `_FILENAME` (the name without the extension), `_EXT`, `_PATH`, `_FOLDER` (the name of the
///   parent folder), `_DIRECTORY` (the full parent folder), `_LENGTH` ("m:ss"), `_LENGTH_SECONDS`,
///   `_BITRATE`, `_SAMPLERATE`, `_CHANNELS` and `_BITSPERSAMPLE`.
/// - `$name(a,b,...)` calls a function. Each argument is a format string too.
/// - Text in single quotes is literal: `'%'` gives "%", `'$'` gives "$", `','` gives ",". Two single quotes
///   (`''`) give one quote.
///
/// Functions: `$upper(x)`, `$lower(x)`, `$caps(x)` (each word starts upper case), `$trim(x)`, `$len(x)`,
/// `$left(x,n)`, `$right(x,n)`, `$num(x,n)` (the number in x, padded with zeros to n digits), `$replace(x,a,b
/// [,a2,b2...])`, `$if(c,a[,b])` (a when c is not empty, else b), `$if2(a,b)` (a when a is not empty, else b),
/// `$ifgreater(x,y,a,b)` (a when the number x is greater than y, else b), `$add(x,y)`, `$sub(x,y)` and
/// `$pad(x,n[,c])` (x padded on the left with c to n characters).

#include <deckcast/base/result.hpp>

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace label {

/// Gives the values of the fields to a format string. The name is canonical (see canonical_field) or starts
/// with "_" and is upper case.
class FieldSource {
public:
    /// Frees the source.
    virtual ~FieldSource() = default;

    /// Gives the value of a field. An empty text means "no value".
    [[nodiscard]] virtual std::string field(std::string_view name) const = 0;
};

/// A field source from a function, for tests and simple uses.
class FunctionFieldSource : public FieldSource {
public:
    /// Makes a source that calls the function for each field.
    explicit FunctionFieldSource(std::function<std::string(std::string_view)> fn) : fn_(std::move(fn)) {}

    /// Calls the function.
    [[nodiscard]] std::string field(std::string_view name) const override { return fn_(name); }

private:
    std::function<std::string(std::string_view)> fn_;
};

/// A compiled format string. Compile it one time, then evaluate it for each file.
class Template {
public:
    /// Makes an empty template, which gives an empty text.
    Template();

    /// Frees the template.
    ~Template();

    /// Copies a template.
    Template(const Template& other);

    /// Moves a template.
    Template(Template&& other) noexcept;

    /// Copies a template.
    Template& operator=(const Template& other);

    /// Moves a template.
    Template& operator=(Template&& other) noexcept;

    /// Compiles a format string. Fails with ErrorCode::parse and a message that gives the position of the
    /// first error, for example an unclosed `%`, an unclosed `(` or an unknown function.
    [[nodiscard]] static dc::Result<Template> compile(std::string_view text);

    /// Gives the text of the template for a file.
    [[nodiscard]] std::string evaluate(const FieldSource& source) const;

    /// Gives the canonical names of the fields that the template reads, without duplicates, in order of use.
    [[nodiscard]] std::vector<std::string> fields() const;

    /// Gives the format string that made the template.
    [[nodiscard]] const std::string& text() const noexcept { return text_; }

    struct Node;

private:
    std::string text_;
    std::vector<Node> nodes_;
};

}  // namespace label

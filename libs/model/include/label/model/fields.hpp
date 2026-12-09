// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// Tag fields by name. Label shows and edits each tag field by an upper-case name, for example TITLE or
/// ALBUMARTIST. These functions map the names to the fields of dc::tags::TrackTags. A name that is not a
/// standard field goes to TrackTags::extra.

#include <deckcast/base/result.hpp>
#include <deckcast/tags/tags.hpp>

#include <span>
#include <string>
#include <string_view>

namespace label {

/// Gives the names of the standard fields, in the order of the tag panel.
[[nodiscard]] std::span<const std::string_view> standard_fields() noexcept;

/// Gives the canonical name of a field: upper case, with aliases replaced. For example "year" gives "YEAR",
/// "tracknumber" gives "TRACK" and "publisher" gives "LABEL".
[[nodiscard]] std::string canonical_field(std::string_view name);

/// Tells if a name (after canonical_field) is a standard field of TrackTags.
[[nodiscard]] bool is_standard_field(std::string_view canonical_name) noexcept;

/// Gives the value of a field as text. An empty text means "no value". TRACK gives "3" or "3/12", and
/// DISCNUMBER gives "1" or "1/2". Several values of an extra field are joined with "; ".
[[nodiscard]] std::string get_field(const dc::tags::TrackTags& tags, std::string_view name);

/// Sets a field from text. An empty text removes the value. Number fields (TRACK, TRACKTOTAL, DISCNUMBER,
/// DISCTOTAL, BPM and the ReplayGain fields) fail with ErrorCode::invalid_argument when the text is not a
/// number. A name that is not a standard field replaces all values of that name in TrackTags::extra.
[[nodiscard]] dc::Result<void> set_field(dc::tags::TrackTags& tags, std::string_view name, std::string_view value);

}  // namespace label

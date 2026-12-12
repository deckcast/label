// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

#include <label/model/types.hpp>

#include <label/model/fields.hpp>

#include "text.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <optional>
#include <utility>

namespace label {

namespace {

using dc::tags::TrackTags;

constexpr std::array<std::string_view, 27> kStandard = {
    "TITLE",
    "ARTIST",
    "ALBUM",
    "YEAR",
    "TRACK",
    "GENRE",
    "COMMENT",
    "ALBUMARTIST",
    "COMPOSER",
    "DISCNUMBER",
    "DATE",
    "TRACKTOTAL",
    "DISCTOTAL",
    "GROUPING",
    "WORK",
    "LABEL",
    "ISRC",
    "CATALOGNUMBER",
    "BARCODE",
    "INITIALKEY",
    "BPM",
    "LYRICS",
    "REPLAYGAIN_TRACK_GAIN",
    "REPLAYGAIN_TRACK_PEAK",
    "REPLAYGAIN_ALBUM_GAIN",
    "REPLAYGAIN_ALBUM_PEAK",
    "COVER",
};

constexpr std::array<std::pair<std::string_view, std::string_view>, 11> kAliases = {{
    {"TRACKNUMBER", "TRACK"},
    {"TOTALTRACKS", "TRACKTOTAL"},
    {"DISC", "DISCNUMBER"},
    {"TOTALDISCS", "DISCTOTAL"},
    {"PUBLISHER", "LABEL"},
    {"ORGANIZATION", "LABEL"},
    {"KEY", "INITIALKEY"},
    {"UNSYNCEDLYRICS", "LYRICS"},
    {"CONTENTGROUP", "WORK"},
    {"ALBUM ARTIST", "ALBUMARTIST"},
    {"CATALOG", "CATALOGNUMBER"},
}};

/// Gives a pointer to the text member of TrackTags for a canonical name, or nullptr.
std::string TrackTags::*text_member(std::string_view name) noexcept {
    static constexpr std::array<std::pair<std::string_view, std::string TrackTags::*>, 16> kText = {{
        {"TITLE", &TrackTags::title},
        {"ARTIST", &TrackTags::artist},
        {"ALBUM", &TrackTags::album},
        {"ALBUMARTIST", &TrackTags::album_artist},
        {"GENRE", &TrackTags::genre},
        {"COMPOSER", &TrackTags::composer},
        {"COMMENT", &TrackTags::comment},
        {"GROUPING", &TrackTags::grouping},
        {"WORK", &TrackTags::work},
        {"LABEL", &TrackTags::label},
        {"ISRC", &TrackTags::isrc},
        {"CATALOGNUMBER", &TrackTags::catalog_number},
        {"BARCODE", &TrackTags::barcode},
        {"INITIALKEY", &TrackTags::key},
        {"DATE", &TrackTags::date},
        {"LYRICS", &TrackTags::lyrics},
    }};
    for (const auto& [n, member] : kText) {
        if (n == name) {
            return member;
        }
    }
    return nullptr;
}

/// Gives a pointer to the optional int member of TrackTags for a canonical name, or nullptr.
std::optional<int> TrackTags::*int_member(std::string_view name) noexcept {
    if (name == "TRACKTOTAL") {
        return &TrackTags::track_total;
    }
    if (name == "DISCTOTAL") {
        return &TrackTags::disc_total;
    }
    return nullptr;
}

/// Gives a pointer to the optional double member of TrackTags for a canonical name, or nullptr.
std::optional<f64> TrackTags::*double_member(std::string_view name) noexcept {
    static constexpr std::array<std::pair<std::string_view, std::optional<f64> TrackTags::*>, 5> kDouble = {{
        {"BPM", &TrackTags::bpm},
        {"REPLAYGAIN_TRACK_GAIN", &TrackTags::replay_gain_track_gain},
        {"REPLAYGAIN_TRACK_PEAK", &TrackTags::replay_gain_track_peak},
        {"REPLAYGAIN_ALBUM_GAIN", &TrackTags::replay_gain_album_gain},
        {"REPLAYGAIN_ALBUM_PEAK", &TrackTags::replay_gain_album_peak},
    }};
    for (const auto& [n, member] : kDouble) {
        if (n == name) {
            return member;
        }
    }
    return nullptr;
}

/// Gives the number of decimals that a double field shows.
int decimals_of(std::string_view name) noexcept {
    if (name == "BPM") {
        return 2;
    }
    return name.ends_with("_PEAK") ? 6 : 2;
}

/// Formats a number with a fixed number of decimals and a point, in all locales.
std::string format_fixed(f64 value, int decimals) {
    long long power = 1;
    for (int i = 0; i < decimals; ++i) {
        power *= 10;
    }
    const long long scaled = std::llround(std::fabs(value) * static_cast<f64>(power));
    const long long whole = scaled / power;
    const long long fraction = scaled % power;
    std::string out = (value < 0 && scaled != 0) ? "-" : "";
    out += std::to_string(whole);
    if (decimals > 0) {
        std::string digits = std::to_string(fraction);
        out += '.';
        out.append(static_cast<usize>(decimals) - digits.size(), '0');
        out += digits;
    }
    return out;
}

/// Formats a BPM value: a whole number without decimals, else up to 2 decimals without trailing zeros.
std::string format_bpm(f64 bpm) {
    std::string text = format_fixed(bpm, 2);
    while (text.back() == '0') {
        text.pop_back();
    }
    if (text.back() == '.') {
        text.pop_back();
    }
    return text;
}

/// Parses a whole number from 0 up, with no other characters. Leading and trailing spaces are ignored.
std::optional<int> parse_int(std::string_view text) {
    text = trim(text);
    int value = 0;
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc{} || end != text.data() + text.size() || value < 0) {
        return std::nullopt;
    }
    return value;
}

/// Parses "n" or "n/m" into a number and an optional total.
std::optional<std::pair<int, std::optional<int>>> parse_position(std::string_view text) {
    const auto slash = text.find('/');
    auto number = parse_int(text.substr(0, slash));
    if (!number) {
        return std::nullopt;
    }
    if (slash == std::string_view::npos) {
        return std::pair{*number, std::optional<int>{}};
    }
    auto total = parse_int(text.substr(slash + 1));
    if (!total) {
        return std::nullopt;
    }
    return std::pair{*number, total};
}

/// Formats "n" or "n/m".
std::string format_position(const std::optional<int>& number, const std::optional<int>& total) {
    if (!number) {
        return total ? "/" + std::to_string(*total) : std::string{};
    }
    std::string out = std::to_string(*number);
    if (total) {
        out += '/';
        out += std::to_string(*total);
    }
    return out;
}

/// Makes the error for a field that needs a number.
dc::Error not_a_number(std::string_view name, std::string_view value) {
    return dc::fail(dc::ErrorCode::invalid_argument,
                    "The field " + std::string(name) + " needs a number, not \"" + std::string(value) + "\".");
}

}  // namespace

/// Gives the standard field names in tag panel order.
std::span<const std::string_view> standard_fields() noexcept {
    // COVER is a pseudo field for the tag panel. It is not a text field.
    return std::span<const std::string_view>(kStandard.data(), kStandard.size() - 1);
}

/// Upper-cases the name and replaces an alias with its canonical name.
std::string canonical_field(std::string_view name) {
    std::string upper = to_upper_ascii(trim(name));
    for (const auto& [alias, canonical] : kAliases) {
        if (upper == alias) {
            return std::string(canonical);
        }
    }
    return upper;
}

/// Tells if the canonical name is one of the standard fields.
bool is_standard_field(std::string_view canonical_name) noexcept {
    const auto fields = standard_fields();
    return std::find(fields.begin(), fields.end(), canonical_name) != fields.end();
}

/// Reads a field of the tags as text.
std::string get_field(const TrackTags& tags, std::string_view name) {
    const std::string key = canonical_field(name);
    if (auto member = text_member(key)) {
        return tags.*member;
    }
    if (key == "YEAR") {
        const auto year = tags.year();
        return year ? std::to_string(*year) : std::string{};
    }
    if (key == "TRACK") {
        return format_position(tags.track_number, tags.track_total);
    }
    if (key == "DISCNUMBER") {
        return format_position(tags.disc_number, tags.disc_total);
    }
    if (auto member = int_member(key)) {
        const auto& v = tags.*member;
        return v ? std::to_string(*v) : std::string{};
    }
    if (auto member = double_member(key)) {
        const auto& v = tags.*member;
        if (!v) {
            return {};
        }
        if (key == "BPM") {
            return format_bpm(*v);
        }
        std::string text = format_fixed(*v, decimals_of(key));
        return key.ends_with("_GAIN") ? text + " dB" : text;
    }
    std::string joined;
    for (const auto& [n, v] : tags.extra) {
        if (n == key) {
            if (!joined.empty()) {
                joined += "; ";
            }
            joined += v;
        }
    }
    return joined;
}

/// Writes a field of the tags from text.
dc::Result<void> set_field(TrackTags& tags, std::string_view name, std::string_view value) {
    const std::string key = canonical_field(name);
    if (key.empty()) {
        return dc::fail(dc::ErrorCode::invalid_argument, "A field needs a name.");
    }
    if (auto member = text_member(key)) {
        tags.*member = std::string(value);
        return {};
    }
    const std::string_view trimmed = trim(value);
    if (key == "YEAR") {
        tags.date = std::string(trimmed);
        return {};
    }
    if (key == "TRACK" || key == "DISCNUMBER") {
        auto& number = key == "TRACK" ? tags.track_number : tags.disc_number;
        auto& total = key == "TRACK" ? tags.track_total : tags.disc_total;
        if (trimmed.empty()) {
            number.reset();
            total.reset();
            return {};
        }
        const auto parsed = parse_position(trimmed);
        if (!parsed) {
            return not_a_number(key, value);
        }
        number = parsed->first;
        total = parsed->second;
        return {};
    }
    if (auto member = int_member(key)) {
        if (trimmed.empty()) {
            (tags.*member).reset();
            return {};
        }
        const auto parsed = parse_int(trimmed);
        if (!parsed) {
            return not_a_number(key, value);
        }
        tags.*member = *parsed;
        return {};
    }
    if (auto member = double_member(key)) {
        if (trimmed.empty()) {
            (tags.*member).reset();
            return {};
        }
        std::string_view number = trimmed;
        if (key.ends_with("_GAIN") && ends_with_ignore_case(number, "db")) {
            number = trim(number.substr(0, number.size() - 2));
        }
        const auto parsed = parse_decimal(number);
        if (!parsed) {
            return not_a_number(key, value);
        }
        tags.*member = *parsed;
        return {};
    }
    std::erase_if(tags.extra, [&](const auto& pair) { return pair.first == key; });
    if (!value.empty()) {
        tags.extra.emplace_back(key, std::string(value));
    }
    return {};
}

}  // namespace label

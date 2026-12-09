// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

#include <label/model/format.hpp>

#include <gtest/gtest.h>

#include <map>
#include <string>

namespace {

/// A field source from a map of values.
label::FunctionFieldSource source(std::map<std::string, std::string> values) {
    return label::FunctionFieldSource([values = std::move(values)](std::string_view name) {
        auto it = values.find(std::string(name));
        return it == values.end() ? std::string{} : it->second;
    });
}

/// Compiles and evaluates a format string. The test fails when the string does not compile.
std::string eval(std::string_view text, const label::FieldSource& src) {
    auto t = label::Template::compile(text);
    EXPECT_TRUE(t.ok()) << text << ": " << (t.ok() ? "" : t.error().message);
    return t.ok() ? t.value().evaluate(src) : std::string{};
}

const auto kSong = source({{"ARTIST", "Daft Punk"},
                           {"TITLE", "one more time"},
                           {"TRACK", "3/12"},
                           {"ALBUM", ""},
                           {"_FILENAME", "01 track"},
                           {"BPM", "123"}});

/// Fields and literal text.
TEST(Format, Fields) {
    EXPECT_EQ(eval("%artist% - %title%", kSong), "Daft Punk - one more time");
    EXPECT_EQ(eval("%_filename%", kSong), "01 track");
    EXPECT_EQ(eval("plain text, (with) commas", kSong), "plain text, (with) commas");
    EXPECT_EQ(eval("", kSong), "");
    EXPECT_EQ(eval("%nothing%", kSong), "");
}

/// Quoted text is literal.
TEST(Format, Quotes) {
    EXPECT_EQ(eval("'%artist%' is %artist%", kSong), "%artist% is Daft Punk");
    EXPECT_EQ(eval("rock''n''roll", kSong), "rock'n'roll");
    EXPECT_EQ(eval("$upper('a,b')", kSong), "A,B");
}

/// Text functions.
TEST(Format, TextFunctions) {
    EXPECT_EQ(eval("$upper(%title%)", kSong), "ONE MORE TIME");
    EXPECT_EQ(eval("$lower(%artist%)", kSong), "daft punk");
    EXPECT_EQ(eval("$caps(%title%)", kSong), "One More Time");
    EXPECT_EQ(eval("[$trim(  x  )]", kSong), "[x]");
    EXPECT_EQ(eval("$len(%artist%)", kSong), "9");
    EXPECT_EQ(eval("$left(%artist%,4)", kSong), "Daft");
    EXPECT_EQ(eval("$right(%artist%,4)", kSong), "Punk");
    EXPECT_EQ(eval("$right(ab,9)", kSong), "ab");
    EXPECT_EQ(eval("$replace(%title%,o,0,e,3)", kSong), "0n3 m0r3 tim3");
    EXPECT_EQ(eval("$pad(7,3,0)", kSong), "007");
    EXPECT_EQ(eval("$pad(x,3)", kSong), "  x");
}

/// Number functions.
TEST(Format, NumberFunctions) {
    EXPECT_EQ(eval("$num(%track%,2)", kSong), "03");
    EXPECT_EQ(eval("$num(%track%,1)", kSong), "3");
    EXPECT_EQ(eval("$num(%album%,2)", kSong), "");
    EXPECT_EQ(eval("$add(%bpm%,2)", kSong), "125");
    EXPECT_EQ(eval("$sub(%bpm%,200)", kSong), "-77");
}

/// Conditions.
TEST(Format, Conditions) {
    EXPECT_EQ(eval("$if(%album%,%album%,No album)", kSong), "No album");
    EXPECT_EQ(eval("$if(%artist%,yes)", kSong), "yes");
    EXPECT_EQ(eval("$if(%album%,yes)", kSong), "");
    EXPECT_EQ(eval("$if2(%album%,%artist%)", kSong), "Daft Punk");
    EXPECT_EQ(eval("$ifgreater(%bpm%,120,fast,slow)", kSong), "fast");
    EXPECT_EQ(eval("$IF(%artist%,a,b)", kSong), "a");
}

/// Nested calls.
TEST(Format, Nested) {
    EXPECT_EQ(eval("$num(%track%,2). $caps($lower(%artist%)) - $left($upper(%title%),3)", kSong),
              "03. Daft Punk - ONE");
}

/// The field list has no duplicates and includes fields inside calls.
TEST(Format, FieldList) {
    auto t = label::Template::compile("%artist% $if(%album%,%album%,%artist%) %_path%");
    ASSERT_TRUE(t.ok());
    EXPECT_EQ(t.value().fields(), (std::vector<std::string>{"ARTIST", "ALBUM", "_PATH"}));
    EXPECT_EQ(t.value().text(), "%artist% $if(%album%,%album%,%artist%) %_path%");
}

/// Errors give the position.
TEST(Format, Errors) {
    const auto error = [](std::string_view text) {
        auto t = label::Template::compile(text);
        EXPECT_FALSE(t.ok()) << text;
        return t.ok() ? std::string{} : t.error().message;
    };
    EXPECT_EQ(error("%artist"), "A % is not closed at character 1.");
    EXPECT_EQ(error("ab %%"), "A field has no name at character 4.");
    EXPECT_EQ(error("$nope(x)"), "The function $nope is unknown at character 1.");
    EXPECT_EQ(error("$upper(x"), "A '(' is not closed at character 1.");
    EXPECT_EQ(error("$upper x"), "A function needs '(' after its name at character 1.");
    EXPECT_EQ(error("$left(x)"), "The function $left has the wrong number of arguments at character 1.");
    EXPECT_EQ(error("'open"), "A quotation mark is not closed at character 1.");
}

/// A copied template gives the same result.
TEST(Format, Copy) {
    auto t = label::Template::compile("$upper(%artist%)");
    ASSERT_TRUE(t.ok());
    label::Template copy = t.value();
    label::Template moved = std::move(copy);
    EXPECT_EQ(moved.evaluate(kSong), "DAFT PUNK");
    EXPECT_EQ(label::Template().evaluate(kSong), "");
}

}  // namespace

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

#include <label/model/format.hpp>

#include <label/model/fields.hpp>

#include "text.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>

namespace label {

/// The functions of the format strings.
enum class Function : std::uint8_t {
    upper,
    lower,
    caps,
    trim,
    len,
    left,
    right,
    num,
    replace,
    if_,
    if2,
    ifgreater,
    add,
    sub,
    pad,
};

/// One part of a compiled template: literal text, a field, or a function call with arguments.
struct Template::Node {
    enum class Kind : std::uint8_t { text, field, call };
    Kind kind{Kind::text};
    std::string text;                     ///< The literal text, or the canonical field name.
    Function function{Function::upper};   ///< The function of a call.
    std::vector<std::vector<Node>> args;  ///< The arguments of a call.
};

namespace {

using Node = Template::Node;

struct FunctionInfo {
    std::string_view name;
    Function function;
    std::size_t min_args;
    std::size_t max_args;
};

constexpr std::array<FunctionInfo, 15> kFunctions = {{
    {"upper", Function::upper, 1, 1},
    {"lower", Function::lower, 1, 1},
    {"caps", Function::caps, 1, 1},
    {"trim", Function::trim, 1, 1},
    {"len", Function::len, 1, 1},
    {"left", Function::left, 2, 2},
    {"right", Function::right, 2, 2},
    {"num", Function::num, 2, 2},
    {"replace", Function::replace, 3, 99},
    {"if", Function::if_, 2, 3},
    {"if2", Function::if2, 2, 2},
    {"ifgreater", Function::ifgreater, 4, 4},
    {"add", Function::add, 2, 2},
    {"sub", Function::sub, 2, 2},
    {"pad", Function::pad, 2, 3},
}};

/// Parses a format string into nodes. One parser runs for each compile() call.
class Parser {
public:
    /// Makes a parser for a text.
    explicit Parser(std::string_view text) : text_(text) {}

    /// Parses the whole text. Gives the nodes or a parse error.
    dc::Result<std::vector<Node>> parse_all() {
        auto nodes = parse_sequence(false);
        if (!error_.empty()) {
            return dc::fail(dc::ErrorCode::parse, error_);
        }
        return nodes;
    }

private:
    /// Records the first error at a position.
    void fail_at(std::size_t pos, std::string_view what) {
        if (error_.empty()) {
            error_ = std::string(what) + " at character " + std::to_string(pos + 1) + ".";
        }
    }

    /// Appends literal text to the nodes, joined with a text node before it.
    static void add_text(std::vector<Node>& nodes, std::string_view text) {
        if (text.empty()) {
            return;
        }
        if (!nodes.empty() && nodes.back().kind == Node::Kind::text) {
            nodes.back().text += text;
            return;
        }
        Node node;
        node.text = std::string(text);
        nodes.push_back(std::move(node));
    }

    /// Parses nodes until the end, or (in an argument) until an unquoted ',' or ')'.
    std::vector<Node> parse_sequence(bool in_argument) {
        std::vector<Node> nodes;
        while (pos_ < text_.size() && error_.empty()) {
            const char c = text_[pos_];
            if (in_argument && (c == ',' || c == ')')) {
                break;
            }
            if (c == '\'') {
                parse_quoted(nodes);
            } else if (c == '%') {
                parse_field(nodes);
            } else if (c == '$') {
                parse_call(nodes);
            } else {
                const std::size_t start = pos_;
                while (pos_ < text_.size()) {
                    const char d = text_[pos_];
                    if (d == '\'' || d == '%' || d == '$' || (in_argument && (d == ',' || d == ')'))) {
                        break;
                    }
                    ++pos_;
                }
                add_text(nodes, text_.substr(start, pos_ - start));
            }
        }
        return nodes;
    }

    /// Parses quoted literal text. '' is one quote.
    void parse_quoted(std::vector<Node>& nodes) {
        const std::size_t start = pos_++;
        if (pos_ < text_.size() && text_[pos_] == '\'') {
            ++pos_;
            add_text(nodes, "'");
            return;
        }
        std::string literal;
        while (pos_ < text_.size()) {
            if (text_[pos_] == '\'') {
                if (pos_ + 1 < text_.size() && text_[pos_ + 1] == '\'') {
                    literal += '\'';
                    pos_ += 2;
                    continue;
                }
                ++pos_;
                add_text(nodes, literal);
                return;
            }
            literal += text_[pos_++];
        }
        fail_at(start, "A quotation mark is not closed");
    }

    /// Parses %name%.
    void parse_field(std::vector<Node>& nodes) {
        const std::size_t start = pos_++;
        const std::size_t end = text_.find('%', pos_);
        if (end == std::string_view::npos) {
            fail_at(start, "A % is not closed");
            return;
        }
        const std::string_view name = text_.substr(pos_, end - pos_);
        pos_ = end + 1;
        if (name.empty()) {
            fail_at(start, "A field has no name");
            return;
        }
        Node node;
        node.kind = Node::Kind::field;
        node.text = name.front() == '_' ? to_upper_ascii(name) : canonical_field(name);
        nodes.push_back(std::move(node));
    }

    /// Parses $name(arg,...).
    void parse_call(std::vector<Node>& nodes) {
        const std::size_t start = pos_++;
        const std::size_t name_start = pos_;
        while (pos_ < text_.size() &&
               ((text_[pos_] >= 'a' && text_[pos_] <= 'z') || (text_[pos_] >= 'A' && text_[pos_] <= 'Z') ||
                (text_[pos_] >= '0' && text_[pos_] <= '9') || text_[pos_] == '_')) {
            ++pos_;
        }
        const std::string_view name = text_.substr(name_start, pos_ - name_start);
        if (pos_ >= text_.size() || text_[pos_] != '(') {
            fail_at(start, "A function needs '(' after its name");
            return;
        }
        const auto info = std::find_if(kFunctions.begin(), kFunctions.end(),
                                       [&](const FunctionInfo& f) { return equals_ignore_case(f.name, name); });
        if (info == kFunctions.end()) {
            fail_at(start, "The function $" + std::string(name) + " is unknown");
            return;
        }
        ++pos_;
        Node node;
        node.kind = Node::Kind::call;
        node.function = info->function;
        while (error_.empty()) {
            node.args.push_back(parse_sequence(true));
            if (pos_ >= text_.size()) {
                fail_at(start, "A '(' is not closed");
                return;
            }
            if (text_[pos_++] == ')') {
                break;
            }
        }
        if (!error_.empty()) {
            return;
        }
        if (node.args.size() < info->min_args || node.args.size() > info->max_args) {
            fail_at(start, "The function $" + std::string(info->name) + " has the wrong number of arguments");
            return;
        }
        nodes.push_back(std::move(node));
    }

    std::string_view text_;
    std::size_t pos_{0};
    std::string error_;
};

/// Reads the leading whole number of a text, for example 3 from "3/12". Gives 0 when there is none.
long long leading_number(std::string_view text) {
    text = trim(text);
    bool negative = false;
    if (!text.empty() && (text.front() == '-' || text.front() == '+')) {
        negative = text.front() == '-';
        text.remove_prefix(1);
    }
    long long value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value);
    return negative ? -value : value;
}

/// Reads a count argument, at least 0.
std::size_t count_of(std::string_view text) {
    const long long n = leading_number(text);
    return n < 0 ? 0 : static_cast<std::size_t>(n);
}

/// Evaluates a sequence of nodes into out.
void evaluate_into(const std::vector<Node>& nodes, const FieldSource& source, std::string& out);

/// Evaluates one argument to a new text.
std::string arg_text(const Node& node, std::size_t index, const FieldSource& source) {
    std::string out;
    if (index < node.args.size()) {
        evaluate_into(node.args[index], source, out);
    }
    return out;
}

/// Evaluates a function call into out.
void call_into(const Node& node, const FieldSource& source, std::string& out) {
    const auto arg = [&](std::size_t i) { return arg_text(node, i, source); };
    switch (node.function) {
        case Function::upper: out += to_upper(arg(0)); return;
        case Function::lower: out += to_lower(arg(0)); return;
        case Function::caps: out += to_title_case(arg(0)); return;
        case Function::trim: out += trim(arg(0)); return;
        case Function::len: out += std::to_string(code_point_count(arg(0))); return;
        case Function::left: {
            const std::string x = arg(0);
            out.append(x, 0, byte_offset_of(x, count_of(arg(1))));
            return;
        }
        case Function::right: {
            const std::string x = arg(0);
            const std::size_t total = code_point_count(x);
            const std::size_t n = std::min(total, count_of(arg(1)));
            out.append(x, byte_offset_of(x, total - n));
            return;
        }
        case Function::num: {
            const std::string x = arg(0);
            const std::string_view t = trim(x);
            if (t.empty()) {
                return;
            }
            const long long value = leading_number(t);
            std::string digits = std::to_string(value < 0 ? -value : value);
            const std::size_t width = count_of(arg(1));
            if (value < 0) {
                out += '-';
            }
            if (digits.size() < width) {
                out.append(width - digits.size(), '0');
            }
            out += digits;
            return;
        }
        case Function::replace: {
            std::string x = arg(0);
            for (std::size_t i = 1; i + 1 < node.args.size(); i += 2) {
                const std::string from = arg(i);
                const std::string to = arg(i + 1);
                if (from.empty()) {
                    continue;
                }
                std::string replaced;
                std::size_t at = 0;
                for (std::size_t hit = x.find(from); hit != std::string::npos; hit = x.find(from, at)) {
                    replaced.append(x, at, hit - at);
                    replaced += to;
                    at = hit + from.size();
                }
                replaced.append(x, at);
                x = std::move(replaced);
            }
            out += x;
            return;
        }
        case Function::if_: out += trim(arg(0)).empty() ? arg(2) : arg(1); return;
        case Function::if2: {
            std::string a = arg(0);
            out += trim(a).empty() ? arg(1) : a;
            return;
        }
        case Function::ifgreater: out += leading_number(arg(0)) > leading_number(arg(1)) ? arg(2) : arg(3); return;
        case Function::add: out += std::to_string(leading_number(arg(0)) + leading_number(arg(1))); return;
        case Function::sub: out += std::to_string(leading_number(arg(0)) - leading_number(arg(1))); return;
        case Function::pad: {
            const std::string x = arg(0);
            const std::size_t width = count_of(arg(1));
            std::string fill = node.args.size() > 2 ? arg(2) : std::string(" ");
            if (fill.empty()) {
                fill = " ";
            }
            const std::size_t fill_end = byte_offset_of(fill, 1);
            for (std::size_t n = code_point_count(x); n < width; ++n) {
                out.append(fill, 0, fill_end);
            }
            out += x;
            return;
        }
    }
}

/// Evaluates nodes into out.
void evaluate_into(const std::vector<Node>& nodes, const FieldSource& source, std::string& out) {
    for (const Node& node : nodes) {
        switch (node.kind) {
            case Node::Kind::text: out += node.text; break;
            case Node::Kind::field: out += source.field(node.text); break;
            case Node::Kind::call: call_into(node, source, out); break;
        }
    }
}

/// Adds the field names of nodes to a list, without duplicates.
void collect_fields(const std::vector<Node>& nodes, std::vector<std::string>& names) {
    for (const Node& node : nodes) {
        if (node.kind == Node::Kind::field && std::find(names.begin(), names.end(), node.text) == names.end()) {
            names.push_back(node.text);
        }
        for (const auto& arg : node.args) {
            collect_fields(arg, names);
        }
    }
}

}  // namespace

/// Makes an empty template.
Template::Template() = default;

/// Frees the template.
Template::~Template() = default;

/// Copies a template.
Template::Template(const Template& other) = default;

/// Moves a template.
Template::Template(Template&& other) noexcept = default;

/// Copies a template.
Template& Template::operator=(const Template& other) = default;

/// Moves a template.
Template& Template::operator=(Template&& other) noexcept = default;

/// Compiles a format string.
dc::Result<Template> Template::compile(std::string_view text) {
    Parser parser(text);
    auto nodes = parser.parse_all();
    if (!nodes.ok()) {
        return nodes.error();
    }
    Template t;
    t.text_ = std::string(text);
    t.nodes_ = std::move(nodes).value();
    return t;
}

/// Evaluates the template.
std::string Template::evaluate(const FieldSource& source) const {
    std::string out;
    evaluate_into(nodes_, source, out);
    return out;
}

/// Lists the fields that the template reads.
std::vector<std::string> Template::fields() const {
    std::vector<std::string> names;
    collect_fields(nodes_, names);
    return names;
}

}  // namespace label

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/core/json.hpp"

#include <cmath>
#include <cstddef>
#include <limits>
#include <locale>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

namespace avant::json {
namespace {

constexpr int kMaxDepth = 64;

class Parser {
 public:
  explicit Parser(std::string_view text) : text_(text) {}

  Result<Value> parse_document() {
    skip_whitespace();
    auto value = parse_value(0);
    if (!value.ok()) {
      return value.status();
    }
    skip_whitespace();
    if (position_ != text_.size()) {
      return error("unexpected trailing content");
    }
    return value;
  }

 private:
  Result<Value> parse_value(int depth) {
    if (depth > kMaxDepth) {
      return error("JSON nesting is too deep");
    }
    if (position_ >= text_.size()) {
      return error("unexpected end of JSON input");
    }
    switch (text_[position_]) {
      case '{':
        return parse_object(depth + 1);
      case '[':
        return parse_array(depth + 1);
      case '"':
        return parse_string_value();
      case 't':
        return parse_literal("true", Type::boolean, true);
      case 'f':
        return parse_literal("false", Type::boolean, false);
      case 'n':
        return parse_literal("null", Type::null, false);
      default:
        return parse_number();
    }
  }

  Result<Value> parse_object(int depth) {
    ++position_;
    Value value;
    value.type = Type::object;
    skip_whitespace();
    if (consume('}')) {
      return value;
    }
    while (true) {
      skip_whitespace();
      if (position_ >= text_.size() || text_[position_] != '"') {
        return error("object key must be a string");
      }
      auto key = parse_string();
      if (!key.ok()) {
        return key.status();
      }
      for (const auto& existing : value.object) {
        if (existing.key == key.value()) {
          return error("duplicate object key '" + key.value() + "'");
        }
      }
      skip_whitespace();
      if (!consume(':')) {
        return error("expected ':' after object key");
      }
      skip_whitespace();
      auto member = parse_value(depth);
      if (!member.ok()) {
        return member.status();
      }
      value.object.push_back(
          Value::Member{std::move(key.value()), std::move(member.value())});
      skip_whitespace();
      if (consume('}')) {
        return value;
      }
      if (!consume(',')) {
        return error("expected ',' or '}' in object");
      }
    }
  }

  Result<Value> parse_array(int depth) {
    ++position_;
    Value value;
    value.type = Type::array;
    skip_whitespace();
    if (consume(']')) {
      return value;
    }
    while (true) {
      skip_whitespace();
      auto element = parse_value(depth);
      if (!element.ok()) {
        return element.status();
      }
      value.array.push_back(std::move(element.value()));
      skip_whitespace();
      if (consume(']')) {
        return value;
      }
      if (!consume(',')) {
        return error("expected ',' or ']' in array");
      }
    }
  }

  Result<Value> parse_string_value() {
    auto text = parse_string();
    if (!text.ok()) {
      return text.status();
    }
    Value value;
    value.type = Type::string;
    value.string = std::move(text.value());
    return value;
  }

  Result<Value> parse_literal(std::string_view literal, Type type,
                              bool boolean) {
    if (text_.substr(position_, literal.size()) != literal) {
      return error("invalid JSON literal");
    }
    position_ += literal.size();
    Value value;
    value.type = type;
    value.boolean = boolean;
    return value;
  }

  static bool is_digit(char character) {
    return character >= '0' && character <= '9';
  }

  Result<Value> parse_number() {
    const std::size_t begin = position_;
    if (position_ < text_.size() && text_[position_] == '-') {
      ++position_;
    }
    if (position_ >= text_.size()) {
      return error("invalid JSON number");
    }
    if (text_[position_] == '0') {
      ++position_;
      if (position_ < text_.size() && is_digit(text_[position_])) {
        return error("JSON numbers cannot have leading zeros");
      }
    } else if (text_[position_] >= '1' && text_[position_] <= '9') {
      while (position_ < text_.size() && is_digit(text_[position_])) {
        ++position_;
      }
    } else {
      return error("invalid JSON number");
    }
    if (position_ < text_.size() && text_[position_] == '.') {
      ++position_;
      if (position_ >= text_.size() || !is_digit(text_[position_])) {
        return error("JSON fraction requires at least one digit");
      }
      while (position_ < text_.size() && is_digit(text_[position_])) {
        ++position_;
      }
    }
    if (position_ < text_.size() &&
        (text_[position_] == 'e' || text_[position_] == 'E')) {
      ++position_;
      if (position_ < text_.size() &&
          (text_[position_] == '+' || text_[position_] == '-')) {
        ++position_;
      }
      if (position_ >= text_.size() || !is_digit(text_[position_])) {
        return error("JSON exponent requires at least one digit");
      }
      while (position_ < text_.size() && is_digit(text_[position_])) {
        ++position_;
      }
    }
    std::istringstream stream{
        std::string(text_.substr(begin, position_ - begin))};
    stream.imbue(std::locale::classic());
    double number = 0.0;
    stream >> number;
    if (!stream || !stream.eof() || !std::isfinite(number)) {
      return error("invalid JSON number");
    }
    Value value;
    value.type = Type::number;
    value.number = number;
    return value;
  }

  Result<std::string> parse_string() {
    ++position_;
    std::string result;
    while (position_ < text_.size()) {
      const char character = text_[position_++];
      if (character == '"') {
        return result;
      }
      if (static_cast<unsigned char>(character) < 0x20) {
        return error_status("unescaped control character in JSON string");
      }
      if (character != '\\') {
        result.push_back(character);
        continue;
      }
      if (position_ >= text_.size()) {
        return error_status("unterminated JSON escape");
      }
      switch (text_[position_++]) {
        case '"':
          result.push_back('"');
          break;
        case '\\':
          result.push_back('\\');
          break;
        case '/':
          result.push_back('/');
          break;
        case 'b':
          result.push_back('\b');
          break;
        case 'f':
          result.push_back('\f');
          break;
        case 'n':
          result.push_back('\n');
          break;
        case 'r':
          result.push_back('\r');
          break;
        case 't':
          result.push_back('\t');
          break;
        case 'u':
          if (!parse_unicode(result)) {
            return error_status("invalid JSON unicode escape");
          }
          break;
        default:
          return error_status("unknown JSON escape");
      }
    }
    return error_status("unterminated JSON string");
  }

  bool parse_hex4(unsigned& codepoint) {
    if (position_ + 4 > text_.size()) {
      return false;
    }
    codepoint = 0;
    for (int index = 0; index < 4; ++index) {
      const char digit = text_[position_++];
      codepoint <<= 4;
      if (digit >= '0' && digit <= '9') {
        codepoint += static_cast<unsigned>(digit - '0');
      } else if (digit >= 'a' && digit <= 'f') {
        codepoint += static_cast<unsigned>(digit - 'a' + 10);
      } else if (digit >= 'A' && digit <= 'F') {
        codepoint += static_cast<unsigned>(digit - 'A' + 10);
      } else {
        return false;
      }
    }
    return true;
  }

  bool parse_unicode(std::string& result) {
    unsigned codepoint = 0;
    if (!parse_hex4(codepoint)) {
      return false;
    }
    if (codepoint >= 0xD800 && codepoint <= 0xDBFF) {
      if (position_ + 6 > text_.size() || text_[position_] != '\\' ||
          text_[position_ + 1] != 'u') {
        return false;
      }
      position_ += 2;
      unsigned low = 0;
      if (!parse_hex4(low) || low < 0xDC00 || low > 0xDFFF) {
        return false;
      }
      codepoint =
          0x10000 + ((codepoint - 0xD800) << 10) + (low - 0xDC00);
    } else if (codepoint >= 0xDC00 && codepoint <= 0xDFFF) {
      return false;
    }
    if (codepoint <= 0x7F) {
      result.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FF) {
      result.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
      result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint <= 0xFFFF) {
      result.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
      result.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
      result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
      result.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
      result.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
      result.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
      result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    return true;
  }

  bool consume(char expected) {
    if (position_ < text_.size() && text_[position_] == expected) {
      ++position_;
      return true;
    }
    return false;
  }

  void skip_whitespace() {
    while (position_ < text_.size() &&
           (text_[position_] == ' ' || text_[position_] == '\t' ||
            text_[position_] == '\n' || text_[position_] == '\r')) {
      ++position_;
    }
  }

  Status error_status(std::string message) const {
    return Status(StatusCode::invalid_argument,
                  std::move(message) + " at byte " +
                      std::to_string(position_));
  }

  Result<Value> error(std::string message) const {
    return error_status(std::move(message));
  }

  std::string_view text_;
  std::size_t position_ = 0;
};

}  // namespace

const Value* Value::find(std::string_view key) const noexcept {
  for (const auto& member : object) {
    if (member.key == key) {
      return &member.value;
    }
  }
  return nullptr;
}

Result<Value> parse(std::string_view text) { return Parser(text).parse_document(); }

std::string escape(std::string_view text) {
  std::string escaped;
  escaped.reserve(text.size());
  constexpr char kHex[] = "0123456789abcdef";
  for (const unsigned char character : text) {
    switch (character) {
      case '"':
        escaped += "\\\"";
        break;
      case '\\':
        escaped += "\\\\";
        break;
      case '\b':
        escaped += "\\b";
        break;
      case '\f':
        escaped += "\\f";
        break;
      case '\n':
        escaped += "\\n";
        break;
      case '\r':
        escaped += "\\r";
        break;
      case '\t':
        escaped += "\\t";
        break;
      default:
        if (character < 0x20) {
          escaped += "\\u00";
          escaped.push_back(kHex[(character >> 4) & 0x0F]);
          escaped.push_back(kHex[character & 0x0F]);
        } else {
          escaped.push_back(static_cast<char>(character));
        }
        break;
    }
  }
  return escaped;
}

std::string quote(std::string_view text) { return "\"" + escape(text) + "\""; }

std::string array(const std::vector<std::string>& values) {
  std::string result = "[";
  for (std::size_t index = 0; index < values.size(); ++index) {
    if (index != 0) {
      result += ", ";
    }
    result += quote(values[index]);
  }
  result += "]";
  return result;
}

}  // namespace avant::json

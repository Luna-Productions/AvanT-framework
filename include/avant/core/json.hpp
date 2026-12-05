// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "avant/core/result.hpp"

namespace avant::json {

enum class Type { null, boolean, number, string, array, object };

// A deliberately small JSON value used for versioned request documents and
// contract tests. It is not a general-purpose DOM and has no external
// dependency. Unknown object members are retained for additive compatibility.
struct Value {
  struct Member;

  Value();
  Type type = Type::null;
  bool boolean = false;
  double number = 0.0;
  std::string string;
  std::vector<Value> array;
  std::vector<Member> object;

  [[nodiscard]] const Value* find(std::string_view key) const noexcept;
  [[nodiscard]] bool is_null() const noexcept { return type == Type::null; }
  [[nodiscard]] bool is_boolean() const noexcept { return type == Type::boolean; }
  [[nodiscard]] bool is_number() const noexcept { return type == Type::number; }
  [[nodiscard]] bool is_string() const noexcept { return type == Type::string; }
  [[nodiscard]] bool is_array() const noexcept { return type == Type::array; }
  [[nodiscard]] bool is_object() const noexcept { return type == Type::object; }
};

struct Value::Member {
  std::string key;
  Value value;
};

inline Value::Value() = default;

[[nodiscard]] Result<Value> parse(std::string_view text);
[[nodiscard]] std::string escape(std::string_view text);
[[nodiscard]] std::string quote(std::string_view text);
[[nodiscard]] std::string array(const std::vector<std::string>& values);

}  // namespace avant::json

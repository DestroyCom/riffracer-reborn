// Minimal JSON reader for the Jellyfin API responses (no dependency).
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace mod::json {

struct Value {
  enum class Type { Null, Bool, Number, String, Array, Object };

  Type type = Type::Null;
  bool boolean = false;
  double number = 0;
  std::string string;  // UTF-8
  std::vector<Value> array;
  std::vector<std::pair<std::string, Value>> object;

  bool isNull() const { return type == Type::Null; }
  bool isString() const { return type == Type::String; }
  bool isNumber() const { return type == Type::Number; }
  bool isArray() const { return type == Type::Array; }

  // Member of an object, or a null value when absent (chainable: v["a"]["b"]).
  const Value& operator[](const char* key) const;
  // Element of an array, or a null value when out of range.
  const Value& at(size_t index) const;
  size_t size() const { return type == Type::Array ? array.size() : 0; }

  // String content, or `fallback` when the value is not a string.
  std::string str(const std::string& fallback = "") const { return isString() ? string : fallback; }
  // Number content, or `fallback` when the value is not a number.
  double num(double fallback = 0) const { return isNumber() ? number : fallback; }

  bool isObject() const { return type == Type::Object; }
  bool isBool() const { return type == Type::Bool; }
  // Member of an object, or null when absent (or not an object).
  Value* find(const std::string& key);
  const Value* find(const std::string& key) const;
  // Sets a member (the value becomes an object if it was null), replacing an existing one.
  Value& set(const std::string& key, Value v);
  void erase(const std::string& key);

  static Value ofString(std::string s);
  static Value ofNumber(double n);
  static Value ofBool(bool b);
  static Value emptyArray();
  static Value emptyObject();
};

// Parses `text`. On failure returns false and describes the problem in `error`.
bool parse(const std::string& text, Value& out, std::string& error);

// Writes a value as compact JSON (integers without a fraction, members in order).
std::string write(const Value& v);

// Quotes and escapes a UTF-8 string for a JSON document.
std::string quote(const std::string& s);

}  // namespace mod::json

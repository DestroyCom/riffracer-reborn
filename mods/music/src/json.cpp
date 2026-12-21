#include "json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace mod::json {

namespace {

const Value kNull;
constexpr int kMaxDepth = 64;

class Parser {
 public:
  explicit Parser(const std::string& text) : s_(text) {}

  bool run(Value& out, std::string& error) {
    if (!value(out, 0) || (skip(), pos_ != s_.size())) {
      if (error_.empty()) error_ = "unexpected data";
      error = error_ + " at offset " + std::to_string(pos_);
      return false;
    }
    return true;
  }

 private:
  const std::string& s_;
  size_t pos_ = 0;
  std::string error_;

  bool fail(const char* message) {
    if (error_.empty()) error_ = message;
    return false;
  }

  void skip() {
    while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\n' || s_[pos_] == '\r')) ++pos_;
  }

  bool literal(const char* word) {
    size_t n = strlen(word);
    if (s_.compare(pos_, n, word) != 0) return fail("invalid literal");
    pos_ += n;
    return true;
  }

  bool value(Value& out, int depth) {
    if (depth > kMaxDepth) return fail("nesting too deep");
    skip();
    if (pos_ >= s_.size()) return fail("unexpected end");
    char c = s_[pos_];
    switch (c) {
      case '{':
        return object(out, depth);
      case '[':
        return array(out, depth);
      case '"':
        out.type = Value::Type::String;
        return string(out.string);
      case 't':
        out.type = Value::Type::Bool;
        out.boolean = true;
        return literal("true");
      case 'f':
        out.type = Value::Type::Bool;
        out.boolean = false;
        return literal("false");
      case 'n':
        out.type = Value::Type::Null;
        return literal("null");
      default:
        return number(out);
    }
  }

  bool number(Value& out) {
    const char* start = s_.c_str() + pos_;
    char* end = nullptr;
    double n = strtod(start, &end);
    if (end == start) return fail("invalid value");
    out.type = Value::Type::Number;
    out.number = n;
    pos_ += static_cast<size_t>(end - start);
    return true;
  }

  static void appendUtf8(std::string& out, unsigned cp) {
    if (cp < 0x80) {
      out += static_cast<char>(cp);
    } else if (cp < 0x800) {
      out += static_cast<char>(0xC0 | (cp >> 6));
      out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
      out += static_cast<char>(0xE0 | (cp >> 12));
      out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
      out += static_cast<char>(0xF0 | (cp >> 18));
      out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
      out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (cp & 0x3F));
    }
  }

  bool hex4(unsigned& out) {
    if (pos_ + 4 > s_.size()) return fail("truncated escape");
    out = 0;
    for (int i = 0; i < 4; ++i) {
      char c = s_[pos_++];
      out <<= 4;
      if (c >= '0' && c <= '9') out |= static_cast<unsigned>(c - '0');
      else if (c >= 'a' && c <= 'f') out |= static_cast<unsigned>(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') out |= static_cast<unsigned>(c - 'A' + 10);
      else return fail("invalid escape");
    }
    return true;
  }

  bool string(std::string& out) {
    ++pos_;  // opening quote
    out.clear();
    while (pos_ < s_.size()) {
      char c = s_[pos_++];
      if (c == '"') return true;
      if (c != '\\') {
        out += c;
        continue;
      }
      if (pos_ >= s_.size()) break;
      char e = s_[pos_++];
      switch (e) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          unsigned cp;
          if (!hex4(cp)) return false;
          if (cp >= 0xD800 && cp <= 0xDBFF && s_.compare(pos_, 2, "\\u") == 0) {
            pos_ += 2;
            unsigned low;
            if (!hex4(low)) return false;
            if (low >= 0xDC00 && low <= 0xDFFF) {
              cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
            } else {
              appendUtf8(out, 0xFFFD);
              cp = low;
            }
          } else if (cp >= 0xD800 && cp <= 0xDFFF) {
            cp = 0xFFFD;  // lone surrogate
          }
          appendUtf8(out, cp);
          break;
        }
        default:
          return fail("invalid escape");
      }
    }
    return fail("unterminated string");
  }

  bool array(Value& out, int depth) {
    ++pos_;
    out.type = Value::Type::Array;
    skip();
    if (pos_ < s_.size() && s_[pos_] == ']') {
      ++pos_;
      return true;
    }
    for (;;) {
      out.array.emplace_back();
      if (!value(out.array.back(), depth + 1)) return false;
      skip();
      if (pos_ >= s_.size()) return fail("unterminated array");
      char c = s_[pos_++];
      if (c == ']') return true;
      if (c != ',') return fail("expected , or ]");
    }
  }

  bool object(Value& out, int depth) {
    ++pos_;
    out.type = Value::Type::Object;
    skip();
    if (pos_ < s_.size() && s_[pos_] == '}') {
      ++pos_;
      return true;
    }
    for (;;) {
      skip();
      if (pos_ >= s_.size() || s_[pos_] != '"') return fail("expected a key");
      std::string key;
      if (!string(key)) return false;
      skip();
      if (pos_ >= s_.size() || s_[pos_++] != ':') return fail("expected :");
      out.object.emplace_back(std::move(key), Value{});
      if (!value(out.object.back().second, depth + 1)) return false;
      skip();
      if (pos_ >= s_.size()) return fail("unterminated object");
      char c = s_[pos_++];
      if (c == '}') return true;
      if (c != ',') return fail("expected , or }");
    }
  }
};

}  // namespace

const Value& Value::operator[](const char* key) const {
  if (type != Type::Object) return kNull;
  for (const auto& member : object) {
    if (member.first == key) return member.second;
  }
  return kNull;
}

const Value& Value::at(size_t index) const {
  return type == Type::Array && index < array.size() ? array[index] : kNull;
}

bool parse(const std::string& text, Value& out, std::string& error) {
  out = Value{};
  return Parser(text).run(out, error);
}

std::string quote(const std::string& s) {
  static const char hex[] = "0123456789abcdef";
  std::string out = "\"";
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          out += "\\u00";
          out += hex[c >> 4];
          out += hex[c & 15];
        } else {
          out += static_cast<char>(c);
        }
    }
  }
  return out + "\"";
}

Value* Value::find(const std::string& key) {
  if (type != Type::Object) return nullptr;
  for (auto& member : object) {
    if (member.first == key) return &member.second;
  }
  return nullptr;
}

const Value* Value::find(const std::string& key) const { return const_cast<Value*>(this)->find(key); }

Value& Value::set(const std::string& key, Value v) {
  if (type != Type::Object) {
    *this = Value();
    type = Type::Object;
  }
  if (Value* existing = find(key)) {
    *existing = std::move(v);
    return *existing;
  }
  object.emplace_back(key, std::move(v));
  return object.back().second;
}

void Value::erase(const std::string& key) {
  for (auto it = object.begin(); it != object.end(); ++it) {
    if (it->first == key) {
      object.erase(it);
      return;
    }
  }
}

Value Value::ofString(std::string s) {
  Value v;
  v.type = Type::String;
  v.string = std::move(s);
  return v;
}

Value Value::ofNumber(double n) {
  Value v;
  v.type = Type::Number;
  v.number = n;
  return v;
}

Value Value::ofBool(bool b) {
  Value v;
  v.type = Type::Bool;
  v.boolean = b;
  return v;
}

Value Value::emptyArray() {
  Value v;
  v.type = Type::Array;
  return v;
}

Value Value::emptyObject() {
  Value v;
  v.type = Type::Object;
  return v;
}

namespace {

void writeTo(const Value& v, std::string& out) {
  switch (v.type) {
    case Value::Type::Null:
      out += "null";
      break;
    case Value::Type::Bool:
      out += v.boolean ? "true" : "false";
      break;
    case Value::Type::Number: {
      char buffer[32];
      if (!std::isfinite(v.number)) {
        out += "null";
      } else if (v.number == std::floor(v.number) && std::fabs(v.number) < 1e15) {
        snprintf(buffer, sizeof buffer, "%lld", static_cast<long long>(v.number));
        out += buffer;
      } else {
        snprintf(buffer, sizeof buffer, "%.15g", v.number);
        if (strtod(buffer, nullptr) != v.number) snprintf(buffer, sizeof buffer, "%.17g", v.number);
        out += buffer;
      }
      break;
    }
    case Value::Type::String:
      out += quote(v.string);
      break;
    case Value::Type::Array:
      out += '[';
      for (size_t i = 0; i < v.array.size(); ++i) {
        if (i) out += ',';
        writeTo(v.array[i], out);
      }
      out += ']';
      break;
    case Value::Type::Object:
      out += '{';
      for (size_t i = 0; i < v.object.size(); ++i) {
        if (i) out += ',';
        out += quote(v.object[i].first);
        out += ':';
        writeTo(v.object[i].second, out);
      }
      out += '}';
      break;
  }
}

}  // namespace

std::string write(const Value& v) {
  std::string out;
  writeTo(v, out);
  return out;
}

}  // namespace mod::json

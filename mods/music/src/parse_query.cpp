#include "parse_query.h"

#include <algorithm>
#include <regex>

namespace mod::parse {

using json::Value;

namespace {

// Comparable form of a Parse value: dates become their ISO string, pointers their objectId.
const Value& normalize(const Value& v) {
  if (v.isObject()) {
    const Value& type = v["__type"];
    if (type.str() == "Date" && v["iso"].isString()) return v["iso"];
    if (type.str() == "Pointer" && v["objectId"].isString()) return v["objectId"];
  }
  return v;
}

bool absent(const Value& v) { return v.isNull(); }

// String(x) of JavaScript, for comparisons between values of different types.
std::string jsString(const Value& v) {
  switch (v.type) {
    case Value::Type::String:
      return v.string;
    case Value::Type::Bool:
      return v.boolean ? "true" : "false";
    case Value::Type::Number:
      return json::write(v);
    case Value::Type::Array: {
      std::string out;
      for (size_t i = 0; i < v.array.size(); ++i) out += (i ? "," : "") + jsString(v.array[i]);
      return out;
    }
    case Value::Type::Object:
      return "[object Object]";
    default:
      return "null";
  }
}

int compare(const Value& a, const Value& b) {
  const Value& x = normalize(a);
  const Value& y = normalize(b);
  if (equal(x, y) && x.type == y.type && !x.isObject() && !x.isArray()) return 0;
  if (absent(x)) return -1;
  if (absent(y)) return 1;
  if (x.isNumber() && y.isNumber()) return x.number < y.number ? -1 : (x.number > y.number ? 1 : 0);
  return jsString(x) < jsString(y) ? -1 : 1;
}

// Equality against an array field means "contains" (Parse semantics).
bool equalsField(const Value& field, const Value& value) {
  if (field.isArray() && !value.isArray()) {
    return std::any_of(field.array.begin(), field.array.end(), [&](const Value& f) { return equal(f, value); });
  }
  return equal(field, value);
}

bool matchCondition(const Value& field, const Value& condition) {
  const bool isOperators =
      condition.isObject() && std::any_of(condition.object.begin(), condition.object.end(),
                                          [](const auto& m) { return !m.first.empty() && m.first[0] == '$'; });
  if (!isOperators) return equalsField(field, condition);

  for (const auto& [op, operand] : condition.object) {
    if (op == "$lt") {
      if (absent(field) || compare(field, operand) >= 0) return false;
    } else if (op == "$lte") {
      if (absent(field) || compare(field, operand) > 0) return false;
    } else if (op == "$gt") {
      if (absent(field) || compare(field, operand) <= 0) return false;
    } else if (op == "$gte") {
      if (absent(field) || compare(field, operand) < 0) return false;
    } else if (op == "$ne") {
      if (equalsField(field, operand)) return false;
    } else if (op == "$in") {
      if (!operand.isArray() || std::none_of(operand.array.begin(), operand.array.end(),
                                             [&](const Value& v) { return equalsField(field, v); })) {
        return false;
      }
    } else if (op == "$nin") {
      if (operand.isArray() && std::any_of(operand.array.begin(), operand.array.end(),
                                           [&](const Value& v) { return equalsField(field, v); })) {
        return false;
      }
    } else if (op == "$all") {
      if (!field.isArray() || !operand.isArray()) return false;
      for (const Value& v : operand.array) {
        if (std::none_of(field.array.begin(), field.array.end(), [&](const Value& f) { return equal(f, v); })) {
          return false;
        }
      }
    } else if (op == "$exists") {
      const bool wanted = operand.isBool() ? operand.boolean : !operand.isNull();
      if (!absent(field) != wanted) return false;
    } else if (op == "$regex") {
      if (!field.isString()) return false;
      auto flags = std::regex::ECMAScript;
      const std::string options = condition["$options"].str();
      if (options.find('i') != std::string::npos) flags |= std::regex::icase;
      if (options.find('m') != std::string::npos) flags |= std::regex::multiline;
      try {
        if (!std::regex_search(field.string, std::regex(operand.str(), flags))) return false;
      } catch (const std::regex_error&) {
        throw QueryError{"invalid regular expression"};
      }
    } else if (op == "$options") {
      // used by $regex
    } else {
      throw QueryError{"unsupported query operator " + op};
    }
  }
  return true;
}

Value project(const Value& object, const std::string& keys) {
  if (keys.empty()) return object;
  Value out = Value::emptyObject();
  for (const char* k : {"objectId", "createdAt", "updatedAt"}) out.set(k, object[k]);
  size_t at = 0;
  while (at <= keys.size()) {
    size_t end = keys.find(',', at);
    if (end == std::string::npos) end = keys.size();
    std::string key = keys.substr(at, end - at);
    key.erase(0, key.find_first_not_of(' '));
    key.erase(key.find_last_not_of(' ') + 1);
    if (const Value* v = object.find(key)) out.set(key, *v);
    at = end + 1;
  }
  return out;
}

}  // namespace

bool equal(const Value& a, const Value& b) {
  const Value& x = normalize(a);
  const Value& y = normalize(b);
  if (x.type != y.type) return false;
  switch (x.type) {
    case Value::Type::Null:
      return true;
    case Value::Type::Bool:
      return x.boolean == y.boolean;
    case Value::Type::Number:
      return x.number == y.number;
    case Value::Type::String:
      return x.string == y.string;
    default:
      return json::write(x) == json::write(y);
  }
}

bool matches(const Value& object, const Value& where) {
  if (!where.isObject()) return true;
  for (const auto& [key, condition] : where.object) {
    if (key == "$or") {
      if (!condition.isArray() || std::none_of(condition.array.begin(), condition.array.end(),
                                               [&](const Value& w) { return matches(object, w); })) {
        return false;
      }
    } else if (key == "$and") {
      if (!condition.isArray() || !std::all_of(condition.array.begin(), condition.array.end(),
                                               [&](const Value& w) { return matches(object, w); })) {
        return false;
      }
    } else if (!matchCondition(object[key.c_str()], condition)) {
      return false;
    }
  }
  return true;
}

Value find(const std::vector<const Value*>& objects, const FindOptions& options) {
  std::vector<const Value*> filtered;
  for (const Value* o : objects) {
    if (!options.where || matches(*o, *options.where)) filtered.push_back(o);
  }
  if (!options.order.empty()) {
    std::vector<std::pair<std::string, int>> keys;
    size_t at = 0;
    while (at <= options.order.size()) {
      size_t end = options.order.find(',', at);
      if (end == std::string::npos) end = options.order.size();
      std::string k = options.order.substr(at, end - at);
      k.erase(0, k.find_first_not_of(' '));
      k.erase(k.find_last_not_of(' ') + 1);
      if (!k.empty()) keys.push_back(k[0] == '-' ? std::make_pair(k.substr(1), -1) : std::make_pair(k, 1));
      at = end + 1;
    }
    std::stable_sort(filtered.begin(), filtered.end(), [&](const Value* a, const Value* b) {
      for (const auto& [field, dir] : keys) {
        const int c = compare((*a)[field.c_str()], (*b)[field.c_str()]);
        if (c != 0) return c * dir < 0;
      }
      return false;
    });
  }
  const size_t skip = static_cast<size_t>(std::max(0L, options.skip.value_or(0)));
  const size_t limit = static_cast<size_t>(std::max(0L, options.limit.value_or(100)));
  Value results = Value::emptyArray();
  for (size_t i = skip; i < filtered.size() && i < skip + limit; ++i) {
    results.array.push_back(project(*filtered[i], options.keys));
  }
  Value out = Value::emptyObject();
  out.set("results", std::move(results));
  if (options.count) out.set("count", Value::ofNumber(static_cast<double>(filtered.size())));
  return out;
}

void applyUpdate(Value& object, const Value& body) {
  if (!body.isObject()) return;
  for (const auto& [key, value] : body.object) {
    if (key == "objectId" || key == "createdAt" || key == "updatedAt" || (!key.empty() && key[0] == '_')) continue;
    if (!value.isObject() || !value["__op"].isString()) {
      object.set(key, value);
      continue;
    }
    const std::string op = value["__op"].str();
    const Value* current = object.find(key);
    std::vector<Value> list = current && current->isArray() ? current->array : std::vector<Value>();
    const std::vector<Value> items = value["objects"].isArray() ? value["objects"].array : std::vector<Value>();
    Value result = Value::emptyArray();
    if (op == "Increment") {
      const double base = current && current->isNumber() ? current->number : 0;
      object.set(key, Value::ofNumber(base + value["amount"].num(1)));
      continue;
    } else if (op == "Delete") {
      object.erase(key);
      continue;
    } else if (op == "Add") {
      result.array = list;
      result.array.insert(result.array.end(), items.begin(), items.end());
    } else if (op == "AddUnique") {
      result.array = list;
      for (const Value& i : items) {
        if (std::none_of(list.begin(), list.end(), [&](const Value& l) { return equal(l, i); })) {
          result.array.push_back(i);
        }
      }
    } else if (op == "Remove") {
      for (const Value& l : list) {
        if (std::none_of(items.begin(), items.end(), [&](const Value& i) { return equal(l, i); })) {
          result.array.push_back(l);
        }
      }
    } else {
      throw QueryError{"unsupported update operation " + op};
    }
    object.set(key, std::move(result));
  }
}

}  // namespace mod::parse

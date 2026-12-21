// Subset of the Parse REST query language used by the game, for the offline server.
// Line-by-line port of server/src/parse/query.ts (same semantics): equality, $lt, $lte,
// $gt, $gte, $ne, $in, $nin, $all, $exists, $regex, $or, $and; Date and Pointer values;
// "order" with "-" for descending; "keys" projection; Parse update operations.
// Portable (no Windows calls): unit-tested natively.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "json.h"

namespace mod::parse {

struct QueryError {
  std::string message;
};

struct FindOptions {
  const json::Value* where = nullptr;
  std::string order;
  std::optional<long> limit;
  std::optional<long> skip;
  std::string keys;
  bool count = false;
};

// True when `object` matches `where` (null where: always). Throws QueryError.
bool matches(const json::Value& object, const json::Value& where);

// {"results":[...]} (plus "count" when asked). Throws QueryError.
json::Value find(const std::vector<const json::Value*>& objects, const FindOptions& options);

// Applies a Parse update body (plain values and __op operations) to an object. Throws QueryError.
void applyUpdate(json::Value& object, const json::Value& body);

// JSON equality of two Parse values (Date and Pointer compared by iso and objectId).
bool equal(const json::Value& a, const json::Value& b);

}  // namespace mod::parse

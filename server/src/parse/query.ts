import type { ParseObject, ParseValue } from "../store.js";

/**
 * Subset of the Parse REST query language used by the Parse .NET SDK:
 * equality, $lt, $lte, $gt, $gte, $ne, $in, $nin, $all, $exists, $regex, $or, $and;
 * Date ({ __type: "Date", iso }) and Pointer ({ __type: "Pointer", objectId }) values;
 * "order" with "-" for descending; "keys" projection.
 */

export class QueryError extends Error {}

type Where = Record<string, unknown>;

/** Comparable form of a Parse value: dates become ISO strings, pointers their objectId. */
function normalize(value: unknown): unknown {
  if (value && typeof value === "object" && !Array.isArray(value)) {
    const v = value as Record<string, unknown>;
    if (v.__type === "Date" && typeof v.iso === "string") return v.iso;
    if (v.__type === "Pointer" && typeof v.objectId === "string") return v.objectId;
  }
  return value;
}

function equal(a: unknown, b: unknown): boolean {
  const x = normalize(a);
  const y = normalize(b);
  if (x === y) return true;
  if (typeof x === "object" && typeof y === "object" && x !== null && y !== null) {
    return JSON.stringify(x) === JSON.stringify(y);
  }
  return false;
}

function compare(a: unknown, b: unknown): number {
  const x = normalize(a);
  const y = normalize(b);
  if (x === y) return 0;
  if (x === undefined || x === null) return -1;
  if (y === undefined || y === null) return 1;
  if (typeof x === "number" && typeof y === "number") return x - y;
  return String(x) < String(y) ? -1 : 1;
}

/** Equality against an array field means "contains" (Parse semantics). */
function equalsField(field: unknown, value: unknown): boolean {
  if (Array.isArray(field) && !Array.isArray(value)) return field.some((f) => equal(f, value));
  return equal(field, value);
}

function matchCondition(field: unknown, condition: unknown): boolean {
  const isOperators =
    condition !== null &&
    typeof condition === "object" &&
    !Array.isArray(condition) &&
    Object.keys(condition).some((k) => k.startsWith("$"));
  if (!isOperators) return equalsField(field, condition);

  for (const [op, operand] of Object.entries(condition as Record<string, unknown>)) {
    switch (op) {
      case "$lt":
        if (!(field !== undefined && compare(field, operand) < 0)) return false;
        break;
      case "$lte":
        if (!(field !== undefined && compare(field, operand) <= 0)) return false;
        break;
      case "$gt":
        if (!(field !== undefined && compare(field, operand) > 0)) return false;
        break;
      case "$gte":
        if (!(field !== undefined && compare(field, operand) >= 0)) return false;
        break;
      case "$ne":
        if (equalsField(field, operand)) return false;
        break;
      case "$in":
        if (!Array.isArray(operand) || !operand.some((v) => equalsField(field, v))) return false;
        break;
      case "$nin":
        if (Array.isArray(operand) && operand.some((v) => equalsField(field, v))) return false;
        break;
      case "$all":
        if (!Array.isArray(field) || !Array.isArray(operand) || !operand.every((v) => field.some((f) => equal(f, v)))) {
          return false;
        }
        break;
      case "$exists":
        if ((field !== undefined && field !== null) !== Boolean(operand)) return false;
        break;
      case "$regex": {
        const options = (condition as Record<string, unknown>).$options;
        const flags = typeof options === "string" ? options.replace(/[^imsx]/g, "").replace("x", "") : "";
        if (typeof field !== "string" || !new RegExp(String(operand), flags).test(field)) return false;
        break;
      }
      case "$options":
        break;
      default:
        throw new QueryError(`unsupported query operator ${op}`);
    }
  }
  return true;
}

export function matches(object: ParseObject, where: Where | undefined): boolean {
  if (!where) return true;
  for (const [key, condition] of Object.entries(where)) {
    if (key === "$or") {
      if (!Array.isArray(condition) || !condition.some((w) => matches(object, w as Where))) return false;
    } else if (key === "$and") {
      if (!Array.isArray(condition) || !condition.every((w) => matches(object, w as Where))) return false;
    } else if (!matchCondition(object[key], condition)) {
      return false;
    }
  }
  return true;
}

export function sortObjects(objects: ParseObject[], order: string | undefined): ParseObject[] {
  if (!order) return objects;
  const keys = order
    .split(",")
    .map((k) => k.trim())
    .filter(Boolean)
    .map((k) => (k.startsWith("-") ? { field: k.slice(1), dir: -1 } : { field: k, dir: 1 }));
  return [...objects].sort((a, b) => {
    for (const { field, dir } of keys) {
      const c = compare(a[field], b[field]);
      if (c !== 0) return c * dir;
    }
    return 0;
  });
}

export function project(object: ParseObject, keys: string | undefined): ParseObject {
  if (!keys) return object;
  const wanted = new Set(keys.split(",").map((k) => k.trim()));
  const out: ParseObject = { objectId: object.objectId, createdAt: object.createdAt, updatedAt: object.updatedAt };
  for (const k of wanted) if (k in object) out[k] = object[k];
  return out;
}

export interface FindOptions {
  where?: Where;
  order?: string;
  limit?: number;
  skip?: number;
  keys?: string;
  count?: boolean;
}

export function find(objects: ParseObject[], options: FindOptions): { results: ParseObject[]; count?: number } {
  const filtered = sortObjects(
    objects.filter((o) => matches(o, options.where)),
    options.order,
  );
  const skip = Math.max(0, options.skip ?? 0);
  const limit = options.limit === undefined ? 100 : Math.max(0, options.limit);
  const results = filtered.slice(skip, skip + limit).map((o) => project(o, options.keys));
  return options.count ? { results, count: filtered.length } : { results };
}

/** Applies a Parse update body (plain values and __op operations) to an object. */
export function applyUpdate(object: Record<string, ParseValue>, body: Record<string, ParseValue>): void {
  for (const [key, value] of Object.entries(body)) {
    if (key === "objectId" || key === "createdAt" || key === "updatedAt" || key.startsWith("_")) continue;
    const op = value && typeof value === "object" && !Array.isArray(value) ? (value as Record<string, unknown>) : null;
    if (!op || typeof op.__op !== "string") {
      object[key] = value;
      continue;
    }
    const current = object[key];
    const list = Array.isArray(current) ? [...current] : [];
    const items = Array.isArray(op.objects) ? op.objects : [];
    switch (op.__op) {
      case "Increment":
        object[key] = (typeof current === "number" ? current : 0) + Number(op.amount ?? 1);
        break;
      case "Delete":
        delete object[key];
        break;
      case "Add":
        object[key] = [...list, ...items];
        break;
      case "AddUnique":
        object[key] = [...list, ...items.filter((i) => !list.some((l) => equal(l, i)))];
        break;
      case "Remove":
        object[key] = list.filter((l) => !items.some((i) => equal(l, i)));
        break;
      default:
        throw new QueryError(`unsupported update operation ${op.__op}`);
    }
  }
}

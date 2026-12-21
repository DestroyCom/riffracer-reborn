// Server address of ParseOctane.dll (Riff Racer): a C string in a fixed 32-byte slot,
// 31 characters at most, with no path and no trailing "/". Same rules as
// server/src/web/public/patch-dll.js. Portable (no Windows calls): unit-tested natively.
#pragma once

#include <cstddef>
#include <optional>
#include <string>

namespace mod::parseoctane {

constexpr size_t kMaxUrlLength = 31;

// Offset of the address slot, or nothing when the file is not a known ParseOctane.dll.
std::optional<size_t> findSlot(const std::string& dll);

// Writes `url` into the slot. Returns false (and leaves `dll` unchanged) when the address
// is invalid or too long, or when the slot is not found.
bool patch(std::string& dll, const std::string& url);

// Address currently stored in the slot (empty when the slot is not found).
std::string readUrl(const std::string& dll);

}  // namespace mod::parseoctane

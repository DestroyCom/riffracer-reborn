#include "parse_octane.h"

#include <algorithm>
#include <regex>

namespace mod::parseoctane {

namespace {

constexpr size_t kSlotSize = kMaxUrlLength + 1;

const char* const kKnownUrls[] = {
    "https://parseapi.back4app.com",
    "http://riffapi.hobune.stream.",
    "http://127.000000000.0.1:5144",
};
const std::string kBefore("system\0\0", 8);
const std::string kAfter("User\0", 5);

bool validUrl(const std::string& url) {
  static const std::regex pattern(R"(^https?://[A-Za-z0-9.-]+(:\d{1,5})?$)");
  return url.size() <= kMaxUrlLength && std::regex_match(url, pattern);
}

std::optional<size_t> checked(const std::string& dll, size_t start) {
  if (start + kSlotSize + kAfter.size() > dll.size()) return std::nullopt;
  if (dll.compare(start + kSlotSize, kAfter.size(), kAfter) != 0) return std::nullopt;
  return start;
}

}  // namespace

std::optional<size_t> findSlot(const std::string& dll) {
  for (const char* known : kKnownUrls) {
    const size_t i = dll.find(std::string(known) + '\0');
    if (i != std::string::npos) return checked(dll, i);
  }
  // Already patched DLL: the slot is located from the neighbouring strings.
  for (size_t before = dll.find(kBefore); before != std::string::npos; before = dll.find(kBefore, before + 1)) {
    const size_t start = before + kBefore.size();
    if (dll.compare(start, 4, "http") == 0) return checked(dll, start);
  }
  return std::nullopt;
}

bool patch(std::string& dll, const std::string& url) {
  if (!validUrl(url)) return false;
  const auto start = findSlot(dll);
  if (!start) return false;
  std::string slot = url;
  slot.resize(kSlotSize, '\0');
  dll.replace(*start, kSlotSize, slot);
  return true;
}

std::string readUrl(const std::string& dll) {
  const auto start = findSlot(dll);
  if (!start) return "";
  const size_t end = dll.find('\0', *start);
  return dll.substr(*start, std::min(end, *start + kSlotSize) - *start);
}

}  // namespace mod::parseoctane

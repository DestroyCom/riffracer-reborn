#include "names.h"

#include <cwctype>
#include <set>

namespace mod::names {

namespace {

constexpr size_t kMaxLength = 100;

bool forbidden(wchar_t c) {
  return c < 0x20 || c == L'<' || c == L'>' || c == L':' || c == L'"' || c == L'/' || c == L'\\' || c == L'|' ||
         c == L'?' || c == L'*';
}

std::wstring lowerCase(std::wstring s) {
  for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
  return s;
}

bool reserved(const std::wstring& base) {
  std::wstring l = lowerCase(base);
  if (l == L"con" || l == L"prn" || l == L"aux" || l == L"nul") return true;
  return l.size() == 4 && (l.compare(0, 3, L"com") == 0 || l.compare(0, 3, L"lpt") == 0) && l[3] >= L'1' &&
         l[3] <= L'9';
}

std::wstring trim(const std::wstring& s) {
  size_t start = s.find_first_not_of(L' ');
  if (start == std::wstring::npos) return L"";
  return s.substr(start, s.find_last_not_of(L' ') - start + 1);
}

}  // namespace

std::wstring sanitize(const std::wstring& name, bool file) {
  std::wstring base = name;
  std::wstring ext;
  if (file) {
    size_t dot = name.rfind(L'.');
    if (dot != std::wstring::npos && dot > 0) {
      base = name.substr(0, dot);
      for (wchar_t c : name.substr(dot))
        if (!forbidden(c)) ext += c;
    }
  }

  std::wstring clean;
  bool space = false;
  for (wchar_t c : base) {
    if (forbidden(c)) c = L'_';
    if (iswspace(c)) {
      space = true;
      continue;
    }
    if (space && !clean.empty()) clean += L' ';
    space = false;
    clean += c;
  }

  size_t max = kMaxLength > ext.size() ? kMaxLength - ext.size() : 1;
  if (clean.size() > max) clean = trim(clean.substr(0, max));
  while (!clean.empty() && (clean.back() == L'.' || clean.back() == L' ')) clean.pop_back();
  if (clean.empty()) clean = L"_";
  if (reserved(clean)) clean += L'_';
  return clean + ext;
}

void makeUnique(std::vector<std::wstring>& names, const std::vector<bool>& files) {
  std::set<std::wstring> seen;
  for (size_t i = 0; i < names.size(); ++i) {
    bool file = i < files.size() && files[i];
    std::wstring clean = sanitize(names[i], file);
    std::wstring name = clean;
    for (int n = 2; seen.count(lowerCase(name)); ++n) {
      size_t dot = file ? clean.rfind(L'.') : std::wstring::npos;
      std::wstring suffix = L" (" + std::to_wstring(n) + L")";
      name = dot != std::wstring::npos && dot > 0 ? clean.substr(0, dot) + suffix + clean.substr(dot) : clean + suffix;
    }
    seen.insert(lowerCase(name));
    names[i] = name;
  }
}

namespace {

// Lowercase, "\" only, without the \\?\ or \??\ prefix.
std::wstring folded(const std::wstring& path) {
  std::wstring out;
  out.reserve(path.size());
  for (wchar_t c : path) out += c == L'/' ? L'\\' : static_cast<wchar_t>(towlower(c));
  if (out.rfind(L"\\\\?\\", 0) == 0 || out.rfind(L"\\??\\", 0) == 0) out.erase(0, 4);
  return out;
}

bool isUnder(const std::wstring& foldedPath, const std::wstring& dir) {
  const std::wstring d = folded(dir);
  return !d.empty() && foldedPath.compare(0, d.size(), d) == 0;
}

}  // namespace

bool isPlayerSong(const std::wstring& path, const std::wstring& gameDir, const std::vector<std::wstring>& songDirs) {
  const std::wstring p = folded(path);
  if (!isUnder(p, gameDir)) return true;
  for (const std::wstring& dir : songDirs) {
    if (isUnder(p, dir)) return true;
  }
  return false;
}

}  // namespace mod::names

// File names shown on the music drive (same rules as server/src/music/tree.ts).
#pragma once

#include <string>
#include <vector>

namespace mod::names {

// Makes a name valid on Windows: forbidden characters replaced by "_", spaces collapsed,
// at most 100 characters (extension kept for files), no trailing dot or space,
// reserved device names (CON, NUL...) suffixed with "_".
std::wstring sanitize(const std::wstring& name, bool file);

// Sanitises `names` in place and appends " (2)", " (3)"... to case-insensitive duplicates.
void makeUnique(std::vector<std::wstring>& names, const std::vector<bool>& files);

}  // namespace mod::names

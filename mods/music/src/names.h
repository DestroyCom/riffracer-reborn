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

// Whether an audio file the game opens (full path) may be the player's song. The game's own
// sounds (menu music, effects) are files of the game folder `gameDir`, so those are not,
// except the files of `songDirs` (the mod's song folders inside the game folder). Folders end
// with a backslash; "/" and "\" are the same, case is ignored.
bool isPlayerSong(const std::wstring& path, const std::wstring& gameDir, const std::vector<std::wstring>& songDirs);

}  // namespace mod::names

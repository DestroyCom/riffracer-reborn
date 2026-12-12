// YouTube search window, opened from R:\YouTube\Search\New search in the game's file
// browser (the browser itself cannot type text).
#pragma once

#include <functional>
#include <optional>
#include <string>

namespace mod::search {

// Window title and control ids, also used by the Windows test harness.
constexpr const wchar_t* kWindowTitle = L"Riff Racer Reborn - YouTube search";
enum ControlId : int { kQuery = 201, kStatus = 202, kSearch = 203, kCancel = 204 };

// Shows the window modally, like the settings window. "Search" calls `run` on a worker
// thread while "Searching..." is shown: when it succeeds the window closes and the query is
// returned; when it fails its error is shown and the window stays open. nullopt when
// cancelled, or when the window is already open.
std::optional<std::wstring> show(const std::function<bool(const std::wstring& query, std::wstring& error)>& run);

}  // namespace mod::search

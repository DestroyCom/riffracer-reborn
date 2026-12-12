// Plain Win32 window (no resource file), shown modally on the thread of the game that
// listed the "Settings" folder, like a message box.

#include "settings_dialog.h"

#include <windows.h>

#include <memory>
#include <string>
#include <vector>

#include "common.h"
#include "sources.h"
#include "youtube_tools.h"

namespace mod::settings {

namespace {

constexpr UINT kTestDone = WM_APP + 1;  // lParam: std::wstring* with the result, owned by the receiver
constexpr UINT kToolsDone = WM_APP + 2;     // wParam: success; lParam: std::wstring* (version or error)
constexpr UINT kToolsProgress = WM_APP + 3;  // lParam: std::wstring* status line
constexpr DWORD kReopenDelayMs = 5000;

LONG g_open = 0;
DWORD g_closedAt = 0;
bool g_hasClosed = false;

struct Texts {
  const wchar_t* jellyfin;
  const wchar_t* jellyfinHint;
  const wchar_t* url;
  const wchar_t* user;
  const wchar_t* password;
  const wchar_t* apiKey;
  const wchar_t* server;
  const wchar_t* serverHint;
  const wchar_t* token;
  const wchar_t* test;
  const wchar_t* save;
  const wchar_t* cancel;
  const wchar_t* testing;
  const wchar_t* nothing;
  const wchar_t* ok;
  const wchar_t* saveFailed;
  const wchar_t* artists;
  const wchar_t* folders;
  const wchar_t* youtube;
  const wchar_t* youtubeHint;
  const wchar_t* youtubeEnable;
  const wchar_t* toolsNone;
  const wchar_t* toolsVersion;
  const wchar_t* toolsChecking;
  const wchar_t* toolsUpdate;
  const wchar_t* toolsInstall;
  const wchar_t* remove;
  const wchar_t* playlistUrl;
  const wchar_t* add;
  const wchar_t* searchLine;
  const wchar_t* playlistLine;
  const wchar_t* badPlaylist;
  const wchar_t* installing;
};

const Texts kEnglish = {
    L"Your Jellyfin server",
    L"Shown as R:\\Jellyfin. Fill the password or an API key.",
    L"Address",
    L"User",
    L"Password",
    L"API key (optional)",
    L"Riff Racer Reborn server (optional)",
    L"Music shared by the server, if it offers some.",
    L"Music token",
    L"Test",
    L"Save",
    L"Cancel",
    L"Testing...",
    L"Nothing to test: fill an address and a user (or a server address and token).",
    L"OK",
    L"Cannot write riffracer-reborn.ini next to the game.",
    L"artists",
    L"folders",
    L"YouTube (optional)",
    L"Fetches songs from YouTube with yt-dlp, against YouTube's terms of service. Your choice.",
    L"Show R:\\YouTube",
    L"Tools: not installed (about 100 MB, downloaded on Save)",
    L"Tools: yt-dlp ",
    L"Tools: checking...",
    L"Update tools",
    L"Install tools",
    L"Remove",
    L"Playlist URL",
    L"Add",
    L"Search: ",
    L"Playlist: ",
    L"Not a playlist address (it must contain \"list=\").",
    L"Installing the YouTube tools...",
};

const Texts kFrench = {
    L"Votre serveur Jellyfin",
    L"Affich\u00e9 dans R:\\Jellyfin. Renseignez le mot de passe ou une cl\u00e9 d'API.",
    L"Adresse",
    L"Utilisateur",
    L"Mot de passe",
    L"Cl\u00e9 d'API (facultatif)",
    L"Serveur Riff Racer Reborn (facultatif)",
    L"Musique partag\u00e9e par le serveur, s'il en propose.",
    L"Jeton musique",
    L"Tester",
    L"Enregistrer",
    L"Annuler",
    L"Test en cours...",
    L"Rien \u00e0 tester : renseignez une adresse et un utilisateur (ou une adresse de serveur et un jeton).",
    L"OK",
    L"Impossible d'\u00e9crire riffracer-reborn.ini \u00e0 c\u00f4t\u00e9 du jeu.",
    L"artistes",
    L"dossiers",
    L"YouTube (facultatif)",
    L"R\u00e9cup\u00e8re des morceaux sur YouTube avec yt-dlp, contre les conditions d'utilisation de YouTube. \u00c0 vous de choisir.",
    L"Afficher R:\\YouTube",
    L"Outils : non install\u00e9s (environ 100 Mo, t\u00e9l\u00e9charg\u00e9s \u00e0 l'enregistrement)",
    L"Outils : yt-dlp ",
    L"Outils : v\u00e9rification...",
    L"Mettre \u00e0 jour",
    L"Installer",
    L"Retirer",
    L"Adresse de playlist",
    L"Ajouter",
    L"Recherche : ",
    L"Playlist : ",
    L"Ce n'est pas une adresse de playlist (elle doit contenir \"list=\").",
    L"Installation des outils YouTube...",
};

const Texts& texts() {
  return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH ? kFrench : kEnglish;
}

struct State {
  HFONT font = nullptr;
  HFONT bold = nullptr;
  bool done = false;
  bool saved = false;
  bool testing = false;
  bool toolsBusy = false;      // install or update running
  bool saveAfterTools = false;  // the install was started by Save
  std::vector<std::wstring> searches;
  std::vector<std::wstring> playlists;
};

std::wstring text(HWND window, int id) {
  HWND control = GetDlgItem(window, id);
  std::wstring value(static_cast<size_t>(GetWindowTextLengthW(control)) + 1, L'\0');
  value.resize(static_cast<size_t>(GetWindowTextW(control, &value[0], static_cast<int>(value.size()))));
  return value;
}

// The settings shown in the window; the others (YouTube searches...) are kept as they are.
SourceSettings fromWindow(HWND window) {
  SourceSettings s = sourceSettings();
  if (auto* state = reinterpret_cast<State*>(GetWindowLongPtrW(window, GWLP_USERDATA))) {
    s.youtubeEnabled = SendDlgItemMessageW(window, kYoutubeEnabled, BM_GETCHECK, 0, 0) == BST_CHECKED;
    s.youtubeSearches = state->searches;
    s.youtubePlaylists = state->playlists;
  }
  s.jellyfinUrl = text(window, kJellyfinUrl);
  s.jellyfinUser = text(window, kJellyfinUser);
  s.jellyfinPassword = text(window, kJellyfinPassword);
  s.jellyfinApiKey = text(window, kJellyfinApiKey);
  s.serverUrl = text(window, kServerUrl);
  s.token = text(window, kServerToken);
  return s;
}

// Tests the sources on a worker thread, so that the window keeps responding.
struct TestJob {
  HWND window;
  SourceSettings settings;
};

DWORD WINAPI testThread(void* param) {
  std::unique_ptr<TestJob> job(static_cast<TestJob*>(param));
  const Texts& t = texts();
  // Same clean-up as when saving.
  for (std::wstring* url : {&job->settings.jellyfinUrl, &job->settings.serverUrl}) {
    while (!url->empty() && (url->back() == L'/' || url->back() == L' ')) url->pop_back();
  }
  std::wstring result;
  // Lists something that needs the connection (and the login for Jellyfin).
  auto check = [&](const wchar_t* name, const std::shared_ptr<sources::Source>& source, const char* key,
                   const wchar_t* unit) {
    if (!source) return;
    std::vector<sources::Item> items;
    std::string error;
    if (!result.empty()) result += L"\r\n";
    result += name;
    result += L": ";
    if (source->list(key, items, error)) {
      result += std::wstring(t.ok) + L" (" + std::to_wstring(items.size()) + L" " + unit + L")";
    } else {
      result += fromUtf8(error);
    }
  };
  check(L"Jellyfin", sources::createJellyfin(job->settings), "artists", t.artists);
  check(L"Server", sources::createServer(job->settings), "", t.folders);
  if (result.empty()) result = t.nothing;

  auto* message = new std::wstring(result);
  if (!PostMessageW(job->window, kTestDone, 0, reinterpret_cast<LPARAM>(message))) delete message;
  return 0;
}

void setBusy(HWND window, bool busy) {
  EnableWindow(GetDlgItem(window, kTest), !busy);
  EnableWindow(GetDlgItem(window, kSave), !busy);
  EnableWindow(GetDlgItem(window, kYoutubeUpdate), !busy);
}

// Saved searches then playlists, one line each.
void fillList(HWND window, const State& state) {
  const Texts& t = texts();
  HWND list = GetDlgItem(window, kYoutubeList);
  SendMessageW(list, LB_RESETCONTENT, 0, 0);
  for (const auto& q : state.searches) {
    SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>((std::wstring(t.searchLine) + q).c_str()));
  }
  for (const auto& url : state.playlists) {
    SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>((std::wstring(t.playlistLine) + url).c_str()));
  }
}

void showVersion(HWND window, const std::wstring& version) {
  const Texts& t = texts();
  SetDlgItemTextW(window, kYoutubeTools, version.empty() ? t.toolsNone : (std::wstring(t.toolsVersion) + version).c_str());
  SetDlgItemTextW(window, kYoutubeUpdate, version.empty() ? t.toolsInstall : t.toolsUpdate);
}

// Tools jobs, on a worker thread: version only, install (missing tools) or update.
enum class ToolsJob { Version, Install, Update };
struct ToolsTask {
  HWND window;
  ToolsJob job;
};

DWORD WINAPI toolsThread(void* param) {
  std::unique_ptr<ToolsTask> task(static_cast<ToolsTask*>(param));
  ReentryGuard guard;
  HWND window = task->window;
  bool ok = true;
  std::string error;
  if (task->job == ToolsJob::Install || (task->job == ToolsJob::Update && !youtube::tools::installed())) {
    ok = youtube::tools::install(
        [window](const std::wstring& line) {
          auto* message = new std::wstring(line);
          if (!PostMessageW(window, kToolsProgress, 0, reinterpret_cast<LPARAM>(message))) delete message;
        },
        error);
  } else if (task->job == ToolsJob::Update) {
    youtube::tools::update();
  }
  auto* result = new std::wstring(ok ? youtube::tools::version() : fromUtf8(error));
  if (!PostMessageW(window, kToolsDone, ok ? 1 : 0, reinterpret_cast<LPARAM>(result))) delete result;
  return 0;
}

void startTools(HWND window, State& state, ToolsJob job) {
  auto* task = new ToolsTask{window, job};
  HANDLE thread = CreateThread(nullptr, 0, toolsThread, task, 0, nullptr);
  if (!thread) {
    delete task;
    return;
  }
  CloseHandle(thread);
  if (job != ToolsJob::Version) {
    state.toolsBusy = true;
    setBusy(window, true);
  }
}

bool saveAndClose(HWND window, State& state) {
  if (!saveSourceSettings(fromWindow(window))) {
    SetDlgItemTextW(window, kStatus, texts().saveFailed);
    return false;
  }
  log(L"settings saved from the settings window");
  state.saved = true;
  DestroyWindow(window);
  return true;
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
  auto* state = reinterpret_cast<State*>(GetWindowLongPtrW(window, GWLP_USERDATA));
  switch (message) {
    case WM_COMMAND: {
      if (!state) break;
      const int id = LOWORD(wParam);
      if (id == kTest && !state->testing) {
        state->testing = true;
        setBusy(window, true);
        SetDlgItemTextW(window, kStatus, texts().testing);
        auto* job = new TestJob{window, fromWindow(window)};
        HANDLE thread = CreateThread(nullptr, 0, testThread, job, 0, nullptr);
        if (thread) {
          CloseHandle(thread);
        } else {
          delete job;
          state->testing = false;
          setBusy(window, false);
        }
        return 0;
      }
      if (id == kSave || id == IDOK) {
        if (state->testing || state->toolsBusy) return 0;
        // YouTube enabled without its tools: they are installed first, then the settings saved.
        if (SendDlgItemMessageW(window, kYoutubeEnabled, BM_GETCHECK, 0, 0) == BST_CHECKED &&
            !youtube::tools::installed()) {
          state->saveAfterTools = true;
          SetDlgItemTextW(window, kStatus, texts().installing);
          startTools(window, *state, ToolsJob::Install);
          return 0;
        }
        saveAndClose(window, *state);
        return 0;
      }
      if (id == kYoutubeUpdate && !state->toolsBusy && !state->testing) {
        SetDlgItemTextW(window, kStatus, youtube::tools::installed() ? L"" : texts().installing);
        startTools(window, *state, ToolsJob::Update);
        return 0;
      }
      if (id == kYoutubeRemove) {
        LRESULT selected = SendDlgItemMessageW(window, kYoutubeList, LB_GETCURSEL, 0, 0);
        if (selected == LB_ERR) return 0;
        size_t index = static_cast<size_t>(selected);
        if (index < state->searches.size()) {
          state->searches.erase(state->searches.begin() + index);
        } else if (index - state->searches.size() < state->playlists.size()) {
          state->playlists.erase(state->playlists.begin() + (index - state->searches.size()));
        }
        fillList(window, *state);
        return 0;
      }
      if (id == kYoutubeAddPlaylist) {
        std::wstring url = text(window, kYoutubePlaylistUrl);
        url.erase(0, url.find_first_not_of(L" \t"));
        url.erase(url.find_last_not_of(L" \t") + 1);
        if (url.find(L"list=") == std::wstring::npos) {
          SetDlgItemTextW(window, kStatus, texts().badPlaylist);
          return 0;
        }
        bool known = false;
        for (const auto& p : state->playlists) known = known || p == url;
        if (!known) state->playlists.push_back(url);
        SetDlgItemTextW(window, kYoutubePlaylistUrl, L"");
        SetDlgItemTextW(window, kStatus, L"");
        fillList(window, *state);
        return 0;
      }
      if (id == kCancel || id == IDCANCEL) {
        DestroyWindow(window);
        return 0;
      }
      break;
    }
    case kToolsProgress: {
      std::unique_ptr<std::wstring> line(reinterpret_cast<std::wstring*>(lParam));
      if (state && !line->empty()) SetDlgItemTextW(window, kStatus, line->c_str());
      return 0;
    }
    case kToolsDone: {
      std::unique_ptr<std::wstring> result(reinterpret_cast<std::wstring*>(lParam));
      if (!state) return 0;
      const bool wasBusy = state->toolsBusy;
      state->toolsBusy = false;
      if (wasBusy) setBusy(window, false);
      if (wParam) {
        showVersion(window, *result);
        if (wasBusy) SetDlgItemTextW(window, kStatus, L"");
        if (state->saveAfterTools) {
          state->saveAfterTools = false;
          saveAndClose(window, *state);
        }
      } else {
        state->saveAfterTools = false;
        showVersion(window, youtube::tools::installed() ? L"?" : L"");
        SetDlgItemTextW(window, kStatus, result->c_str());
      }
      return 0;
    }
    case kTestDone: {
      std::unique_ptr<std::wstring> result(reinterpret_cast<std::wstring*>(lParam));
      if (!state) return 0;
      state->testing = false;
      setBusy(window, false);
      SetDlgItemTextW(window, kStatus, result->c_str());
      return 0;
    }
    case WM_CLOSE:
      DestroyWindow(window);
      return 0;
    case WM_DESTROY:
      if (state) state->done = true;
      return 0;
  }
  return DefWindowProcW(window, message, wParam, lParam);
}

struct WindowSearch {
  DWORD process;
  HWND found;
};

BOOL CALLBACK findGameWindow(HWND w, LPARAM param) {
  auto* s = reinterpret_cast<WindowSearch*>(param);
  DWORD process = 0;
  GetWindowThreadProcessId(w, &process);
  if (process == s->process && IsWindowVisible(w) && !GetWindow(w, GW_OWNER)) {
    s->found = w;
    return FALSE;
  }
  return TRUE;
}

// A visible top-level window of the game, to own the settings window.
HWND gameWindow() {
  WindowSearch search{GetCurrentProcessId(), nullptr};
  EnumWindows(findGameWindow, reinterpret_cast<LPARAM>(&search));
  return search.found;
}

// Brings the game back once the window is closed, without waiting for its window thread:
// ShowWindowAsync and SetForegroundWindow only post to it.
void backToGame(HWND game) {
  if (IsIconic(game)) ShowWindowAsync(game, SW_RESTORE);
  SetForegroundWindow(game);
}

bool run() {
  const Texts& t = texts();
  HINSTANCE instance = nullptr;
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     reinterpret_cast<LPCWSTR>(&windowProc), &instance);

  static const wchar_t* const kClass = L"RiffRacerRebornSettings";
  WNDCLASSEXW wc = {};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = windowProc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
  wc.lpszClassName = kClass;
  if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
    log(L"settings window: cannot register the window class (error %lu)", GetLastError());
    return false;
  }

  // Sizes in 96 DPI pixels, scaled to the screen.
  HDC screen = GetDC(nullptr);
  const int dpi = GetDeviceCaps(screen, LOGPIXELSY);
  ReleaseDC(nullptr, screen);
  auto px = [dpi](int v) { return MulDiv(v, dpi, 96); };

  State state;
  NONCLIENTMETRICSW metrics = {};
  metrics.cbSize = sizeof(metrics);
  SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
  state.font = CreateFontIndirectW(&metrics.lfMessageFont);
  LOGFONTW boldFont = metrics.lfMessageFont;
  boldFont.lfWeight = FW_BOLD;
  state.bold = CreateFontIndirectW(&boldFont);

  const int margin = px(14), labelWidth = px(130), fieldWidth = px(300), row = px(30), editHeight = px(23);
  const int clientWidth = margin * 3 + labelWidth + fieldWidth;
  const int listHeight = px(84);
  const int clientHeight = margin * 2 + row * 16 + px(40) + listHeight + px(36);

  const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
  const DWORD exStyle = WS_EX_DLGMODALFRAME | WS_EX_TOPMOST;
  RECT frame = {0, 0, clientWidth, clientHeight};
  AdjustWindowRectEx(&frame, style, FALSE, exStyle);
  const int width = frame.right - frame.left, height = frame.bottom - frame.top;

  // The game lists folders on a worker thread while its window thread waits for the result.
  // A window of another thread must then neither own this one nor be disabled from here: both
  // wait for that window thread, which waits for us (the game froze for good). The game
  // cannot be used meanwhile anyway.
  HWND game = gameWindow();
  HWND owner = game && GetWindowThreadProcessId(game, nullptr) == GetCurrentThreadId() ? game : nullptr;
  RECT area;
  if (!game || !GetWindowRect(game, &area)) SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
  const int x = area.left + (area.right - area.left - width) / 2;
  const int y = area.top + (area.bottom - area.top - height) / 2;

  HWND window =
      CreateWindowExW(exStyle, kClass, kWindowTitle, style, x, y, width, height, owner, nullptr, instance, nullptr);
  if (!window) {
    log(L"settings window: cannot create the window (error %lu)", GetLastError());
    DeleteObject(state.font);
    DeleteObject(state.bold);
    return false;
  }
  SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&state));

  auto add = [&](const wchar_t* cls, const wchar_t* label, DWORD controlStyle, DWORD controlExStyle, int id, int cx,
                 int cy, int cw, int ch, HFONT font) {
    HWND control = CreateWindowExW(controlExStyle, cls, label, WS_CHILD | WS_VISIBLE | controlStyle, cx, cy, cw, ch,
                                   window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
    return control;
  };
  const SourceSettings current = sourceSettings();
  int top = margin;
  auto heading = [&](const wchar_t* title, const wchar_t* hint) {
    add(L"STATIC", title, 0, 0, -1, margin, top, clientWidth - margin * 2, px(18), state.bold);
    top += px(20);
    add(L"STATIC", hint, 0, 0, -1, margin, top, clientWidth - margin * 2, px(18), state.font);
    top += px(26);
  };
  auto field = [&](const wchar_t* label, int id, const std::wstring& value, bool secret) {
    add(L"STATIC", label, 0, 0, -1, margin, top + px(3), labelWidth, px(18), state.font);
    DWORD editStyle = WS_TABSTOP | ES_AUTOHSCROLL | (secret ? ES_PASSWORD : 0);
    add(L"EDIT", value.c_str(), editStyle, WS_EX_CLIENTEDGE, id, margin * 2 + labelWidth, top, fieldWidth,
        editHeight, state.font);
    top += row;
  };

  heading(t.jellyfin, t.jellyfinHint);
  field(t.url, kJellyfinUrl, current.jellyfinUrl, false);
  field(t.user, kJellyfinUser, current.jellyfinUser, false);
  field(t.password, kJellyfinPassword, current.jellyfinPassword, true);
  field(t.apiKey, kJellyfinApiKey, current.jellyfinApiKey, true);
  top += px(8);
  heading(t.server, t.serverHint);
  field(t.url, kServerUrl, current.serverUrl, false);
  field(t.token, kServerToken, current.token, true);
  top += px(8);
  heading(t.youtube, t.youtubeHint);
  const int innerWidth = clientWidth - margin * 2, smallButton = px(110);
  HWND enabled = add(L"BUTTON", t.youtubeEnable, WS_TABSTOP | BS_AUTOCHECKBOX, 0, kYoutubeEnabled, margin, top,
                     innerWidth, px(20), state.font);
  SendMessageW(enabled, BM_SETCHECK, current.youtubeEnabled ? BST_CHECKED : BST_UNCHECKED, 0);
  top += row;
  add(L"STATIC", t.toolsChecking, SS_LEFT, 0, kYoutubeTools, margin, top + px(5), innerWidth - smallButton - margin,
      px(18), state.font);
  add(L"BUTTON", t.toolsUpdate, WS_TABSTOP | BS_PUSHBUTTON, 0, kYoutubeUpdate, clientWidth - margin - smallButton, top,
      smallButton, px(26), state.font);
  top += row;
  add(L"LISTBOX", L"", WS_TABSTOP | WS_VSCROLL | LBS_NOINTEGRALHEIGHT | LBS_NOTIFY, WS_EX_CLIENTEDGE, kYoutubeList,
      margin, top, innerWidth - smallButton - margin, listHeight, state.font);
  add(L"BUTTON", t.remove, WS_TABSTOP | BS_PUSHBUTTON, 0, kYoutubeRemove, clientWidth - margin - smallButton, top,
      smallButton, px(26), state.font);
  top += listHeight + px(8);
  add(L"STATIC", t.playlistUrl, 0, 0, -1, margin, top + px(3), labelWidth, px(18), state.font);
  add(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, kYoutubePlaylistUrl, margin * 2 + labelWidth, top,
      fieldWidth - smallButton - margin, editHeight, state.font);
  add(L"BUTTON", t.add, WS_TABSTOP | BS_PUSHBUTTON, 0, kYoutubeAddPlaylist, clientWidth - margin - smallButton, top,
      smallButton, px(26), state.font);
  top += row;
  state.searches = current.youtubeSearches;
  state.playlists = current.youtubePlaylists;
  fillList(window, state);
  startTools(window, state, ToolsJob::Version);

  add(L"STATIC", L"", SS_LEFT, 0, kStatus, margin, top, clientWidth - margin * 2, px(48), state.font);
  const int buttonWidth = px(96), buttonHeight = px(28), buttonTop = clientHeight - margin - buttonHeight;
  add(L"BUTTON", t.test, WS_TABSTOP | BS_PUSHBUTTON, 0, kTest, margin, buttonTop, buttonWidth, buttonHeight,
      state.font);
  add(L"BUTTON", t.cancel, WS_TABSTOP | BS_PUSHBUTTON, 0, kCancel, clientWidth - margin - buttonWidth, buttonTop,
      buttonWidth, buttonHeight, state.font);
  add(L"BUTTON", t.save, WS_TABSTOP | BS_DEFPUSHBUTTON, 0, kSave, clientWidth - margin * 2 - buttonWidth * 2,
      buttonTop, buttonWidth, buttonHeight, state.font);

  // Modal like a message box: the game window is disabled while the settings window is open.
  const bool ownerWasEnabled = owner && IsWindowEnabled(owner);
  if (ownerWasEnabled) EnableWindow(owner, FALSE);
  ShowWindow(window, SW_SHOW);
  SetForegroundWindow(window);
  SetFocus(GetDlgItem(window, kJellyfinUrl));

  bool quit = false;
  WPARAM quitCode = 0;
  MSG msg;
  while (!state.done) {
    BOOL got = GetMessageW(&msg, nullptr, 0, 0);
    if (got == 0) {  // WM_QUIT: close the window and give the message back to the game.
      quit = true;
      quitCode = msg.wParam;
      DestroyWindow(window);
      break;
    }
    if (got == -1) break;
    if (IsDialogMessageW(window, &msg)) continue;
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  if (ownerWasEnabled) {
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
  } else if (game && !owner) {
    backToGame(game);
  }
  if (IsWindow(window)) DestroyWindow(window);
  // A test still running posts to a window that no longer exists: its message is dropped.
  DeleteObject(state.font);
  DeleteObject(state.bold);
  if (quit) PostQuitMessage(static_cast<int>(quitCode));
  return state.saved;
}

}  // namespace

bool show() {
  if (InterlockedCompareExchange(&g_open, 1, 0) != 0) return false;
  if (g_hasClosed && GetTickCount() - g_closedAt < kReopenDelayMs) {
    InterlockedExchange(&g_open, 0);
    return false;
  }
  log(L"settings window opened");
  bool saved;
  {
    ReentryGuard guard;
    saved = run();
  }
  log(L"settings window closed%ls", saved ? L", settings saved" : L"");
  g_closedAt = GetTickCount();
  g_hasClosed = true;
  InterlockedExchange(&g_open, 0);
  return saved;
}

}  // namespace mod::settings

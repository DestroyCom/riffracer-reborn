// Plain Win32 window (no resource file), shown modally on the thread of the game that
// listed the "Settings" folder, like a message box.

#include "settings_dialog.h"

#include <windows.h>

#include <memory>
#include <string>
#include <vector>

#include "common.h"
#include "sources.h"

namespace mod::settings {

namespace {

constexpr UINT kTestDone = WM_APP + 1;  // lParam: std::wstring* with the result, owned by the receiver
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
        if (state->testing) return 0;
        if (!saveSourceSettings(fromWindow(window))) {
          SetDlgItemTextW(window, kStatus, texts().saveFailed);
          return 0;
        }
        log(L"settings saved from the settings window");
        state->saved = true;
        DestroyWindow(window);
        return 0;
      }
      if (id == kCancel || id == IDCANCEL) {
        DestroyWindow(window);
        return 0;
      }
      break;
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
  const int clientHeight = margin * 2 + row * 11 + px(40);

  const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
  const DWORD exStyle = WS_EX_DLGMODALFRAME | WS_EX_TOPMOST;
  RECT frame = {0, 0, clientWidth, clientHeight};
  AdjustWindowRectEx(&frame, style, FALSE, exStyle);
  const int width = frame.right - frame.left, height = frame.bottom - frame.top;

  HWND owner = gameWindow();
  RECT area;
  if (!owner || !GetWindowRect(owner, &area)) SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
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

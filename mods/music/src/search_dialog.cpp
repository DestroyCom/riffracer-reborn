// Plain Win32 window (no resource file), shown modally on the thread of the game that
// listed the "New search" folder. Same look as the settings window.

#include "search_dialog.h"

#include <windows.h>

#include <memory>

#include "common.h"

namespace mod::search {

namespace {

constexpr UINT kSearchDone = WM_APP + 1;  // wParam: success; lParam: std::wstring* error, owned by the receiver

LONG g_open = 0;

struct Texts {
  const wchar_t* heading;
  const wchar_t* hint;
  const wchar_t* search;
  const wchar_t* cancel;
  const wchar_t* searching;
  const wchar_t* empty;
};

const Texts kEnglish = {
    L"Search YouTube",
    L"Song, artist... The results are saved in R:\\YouTube\\Search.",
    L"Search",
    L"Cancel",
    L"Searching...",
    L"Type something to search for.",
};

const Texts kFrench = {
    L"Rechercher sur YouTube",
    L"Titre, artiste... Les r\u00e9sultats sont gard\u00e9s dans R:\\YouTube\\Search.",
    L"Rechercher",
    L"Annuler",
    L"Recherche en cours...",
    L"Saisissez quelque chose \u00e0 rechercher.",
};

const Texts& texts() {
  return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH ? kFrench : kEnglish;
}

struct State {
  const std::function<bool(const std::wstring&, std::wstring&)>* run = nullptr;
  HFONT font = nullptr;
  HFONT bold = nullptr;
  bool done = false;
  bool searching = false;
  std::wstring query;
  std::optional<std::wstring> result;
};

// The job keeps its own copy of `run`: after Cancel, a search still running outlives the window.
struct Job {
  HWND window;
  std::wstring query;
  std::function<bool(const std::wstring&, std::wstring&)> run;
};

DWORD WINAPI searchThread(void* param) {
  std::unique_ptr<Job> job(static_cast<Job*>(param));
  ReentryGuard guard;
  auto* error = new std::wstring();
  bool ok = job->run(job->query, *error);
  if (!PostMessageW(job->window, kSearchDone, ok ? 1 : 0, reinterpret_cast<LPARAM>(error))) delete error;
  return 0;
}

std::wstring queryText(HWND window) {
  HWND control = GetDlgItem(window, kQuery);
  std::wstring value(static_cast<size_t>(GetWindowTextLengthW(control)) + 1, L'\0');
  value.resize(static_cast<size_t>(GetWindowTextW(control, &value[0], static_cast<int>(value.size()))));
  value.erase(0, value.find_first_not_of(L" \t"));
  value.erase(value.find_last_not_of(L" \t") + 1);
  return value;
}

void setBusy(HWND window, bool busy) {
  EnableWindow(GetDlgItem(window, kSearch), !busy);
  EnableWindow(GetDlgItem(window, kQuery), !busy);
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
  auto* state = reinterpret_cast<State*>(GetWindowLongPtrW(window, GWLP_USERDATA));
  switch (message) {
    case WM_COMMAND: {
      if (!state) break;
      const int id = LOWORD(wParam);
      if ((id == kSearch || id == IDOK) && !state->searching) {
        std::wstring query = queryText(window);
        if (query.empty()) {
          SetDlgItemTextW(window, kStatus, texts().empty);
          return 0;
        }
        state->searching = true;
        state->query = query;
        setBusy(window, true);
        SetDlgItemTextW(window, kStatus, texts().searching);
        auto* job = new Job{window, query, *state->run};
        HANDLE thread = CreateThread(nullptr, 0, searchThread, job, 0, nullptr);
        if (thread) {
          CloseHandle(thread);
        } else {
          delete job;
          state->searching = false;
          setBusy(window, false);
        }
        return 0;
      }
      if (id == kCancel || id == IDCANCEL) {
        // A search still running finishes on its own; its result is dropped.
        DestroyWindow(window);
        return 0;
      }
      break;
    }
    case kSearchDone: {
      std::unique_ptr<std::wstring> error(reinterpret_cast<std::wstring*>(lParam));
      if (!state) return 0;
      state->searching = false;
      if (wParam) {
        state->result = state->query;
        DestroyWindow(window);
        return 0;
      }
      setBusy(window, false);
      SetDlgItemTextW(window, kStatus, error->c_str());
      SetFocus(GetDlgItem(window, kQuery));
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

std::optional<std::wstring> runWindow(const std::function<bool(const std::wstring&, std::wstring&)>& run) {
  const Texts& t = texts();
  HINSTANCE instance = nullptr;
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     reinterpret_cast<LPCWSTR>(&windowProc), &instance);

  static const wchar_t* const kClass = L"RiffRacerRebornSearch";
  WNDCLASSEXW wc = {};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = windowProc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
  wc.lpszClassName = kClass;
  if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
    log(L"search window: cannot register the window class (error %lu)", GetLastError());
    return std::nullopt;
  }

  HDC screen = GetDC(nullptr);
  const int dpi = GetDeviceCaps(screen, LOGPIXELSY);
  ReleaseDC(nullptr, screen);
  auto px = [dpi](int v) { return MulDiv(v, dpi, 96); };

  State state;
  state.run = &run;
  NONCLIENTMETRICSW metrics = {};
  metrics.cbSize = sizeof(metrics);
  SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
  state.font = CreateFontIndirectW(&metrics.lfMessageFont);
  LOGFONTW boldFont = metrics.lfMessageFont;
  boldFont.lfWeight = FW_BOLD;
  state.bold = CreateFontIndirectW(&boldFont);

  const int margin = px(14), width = px(440), editHeight = px(23);
  const int clientWidth = margin * 2 + width;
  const int clientHeight = margin * 2 + px(20) + px(26) + editHeight + px(10) + px(36) + px(10) + px(28);

  const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
  const DWORD exStyle = WS_EX_DLGMODALFRAME | WS_EX_TOPMOST;
  RECT frame = {0, 0, clientWidth, clientHeight};
  AdjustWindowRectEx(&frame, style, FALSE, exStyle);
  const int frameWidth = frame.right - frame.left, frameHeight = frame.bottom - frame.top;

  // Not owned by a game window of another thread, which waits for this one (see settings_dialog.cpp).
  HWND game = gameWindow();
  HWND owner = game && GetWindowThreadProcessId(game, nullptr) == GetCurrentThreadId() ? game : nullptr;
  RECT area;
  if (!game || !GetWindowRect(game, &area)) SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
  const int x = area.left + (area.right - area.left - frameWidth) / 2;
  const int y = area.top + (area.bottom - area.top - frameHeight) / 2;

  HWND window = CreateWindowExW(exStyle, kClass, kWindowTitle, style, x, y, frameWidth, frameHeight, owner, nullptr,
                                instance, nullptr);
  if (!window) {
    log(L"search window: cannot create the window (error %lu)", GetLastError());
    DeleteObject(state.font);
    DeleteObject(state.bold);
    return std::nullopt;
  }
  SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&state));

  auto add = [&](const wchar_t* cls, const wchar_t* label, DWORD controlStyle, DWORD controlExStyle, int id, int cx,
                 int cy, int cw, int ch, HFONT font) {
    HWND control = CreateWindowExW(controlExStyle, cls, label, WS_CHILD | WS_VISIBLE | controlStyle, cx, cy, cw, ch,
                                   window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
    return control;
  };
  int top = margin;
  add(L"STATIC", t.heading, 0, 0, -1, margin, top, width, px(18), state.bold);
  top += px(20);
  add(L"STATIC", t.hint, 0, 0, -1, margin, top, width, px(18), state.font);
  top += px(26);
  add(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, kQuery, margin, top, width, editHeight, state.font);
  top += editHeight + px(10);
  add(L"STATIC", L"", SS_LEFT, 0, kStatus, margin, top, width, px(36), state.font);
  const int buttonWidth = px(96), buttonHeight = px(28), buttonTop = clientHeight - margin - buttonHeight;
  add(L"BUTTON", t.cancel, WS_TABSTOP | BS_PUSHBUTTON, 0, kCancel, clientWidth - margin - buttonWidth, buttonTop,
      buttonWidth, buttonHeight, state.font);
  add(L"BUTTON", t.search, WS_TABSTOP | BS_DEFPUSHBUTTON, 0, kSearch, clientWidth - margin * 2 - buttonWidth * 2,
      buttonTop, buttonWidth, buttonHeight, state.font);

  const bool ownerWasEnabled = owner && IsWindowEnabled(owner);
  if (ownerWasEnabled) EnableWindow(owner, FALSE);
  ShowWindow(window, SW_SHOW);
  SetForegroundWindow(window);
  SetFocus(GetDlgItem(window, kQuery));

  bool quit = false;
  WPARAM quitCode = 0;
  MSG msg;
  while (!state.done) {
    BOOL got = GetMessageW(&msg, nullptr, 0, 0);
    if (got == 0) {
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
  DeleteObject(state.font);
  DeleteObject(state.bold);
  if (quit) PostQuitMessage(static_cast<int>(quitCode));
  return state.result;
}

}  // namespace

std::optional<std::wstring> show(const std::function<bool(const std::wstring& query, std::wstring& error)>& run) {
  if (InterlockedCompareExchange(&g_open, 1, 0) != 0) return std::nullopt;
  log(L"search window opened");
  std::optional<std::wstring> result;
  {
    ReentryGuard guard;
    result = runWindow(run);
  }
  log(L"search window closed%ls", result ? L" after a search" : L"");
  InterlockedExchange(&g_open, 0);
  return result;
}

}  // namespace mod::search

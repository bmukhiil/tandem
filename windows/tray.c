#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0A00
#include <windows.h>

#include <commctrl.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <stdint.h>
#include <strsafe.h>

#include <windowsx.h>

extern uint32_t configure(uint32_t, int);
extern uint32_t snapshot(size_t);
extern void begin_sync(void);
extern void manual(void);
#define CLASS L"Tandem.Flyout.2"
#define PREF L"Software\\Tandem"
#define RUN L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define CALLBACK_TRAY (WM_APP + 1)
#define SHOW (WM_APP + 2)
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define W 224
#define H (edit ? 202 : 115)
static HWND win, buttons[12];
static HINSTANCE inst;
static int dpi = 96, edit, paused, startup, hover = -1, dark, high;
static DWORD channels, draft, values[4];
static UINT recreated;
static ULONGLONG dismissed;
static NOTIFYICONDATAW ni;
static COLORREF bg, fg, muted, card, edge, accent, onaccent, hot, green, warn;
static HFONT strong, icons, mini;
static WCHAR message[120];
static int px(int n) { return MulDiv(n, dpi, 96); }
static RECT box(int x, int y, int w, int h) {
  RECT r = {px(x), px(y), px(x + w), px(y + h)};
  return r;
}
static DWORD pref(LPCWSTR key, LPCWSTR name, DWORD fallback) {
  DWORD n = 0, size = sizeof(n);
  return RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_DWORD, NULL, &n,
                      &size) == ERROR_SUCCESS
             ? n
             : fallback;
}
static int save(LPCWSTR name, DWORD v) {
  return RegSetKeyValueW(HKEY_CURRENT_USER, PREF, name, REG_DWORD, &v,
                         sizeof(v)) == ERROR_SUCCESS;
}
static void theme(void) {
  HIGHCONTRASTW c = {0};
  c.cbSize = sizeof(c);
  SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(c), &c, 0);
  high = (c.dwFlags & HCF_HIGHCONTRASTON) != 0;
  dark = !pref(
      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
      L"AppsUseLightTheme", 1);
  bg = dark ? RGB(31, 32, 35) : RGB(246, 247, 250);
  card = dark ? RGB(43, 45, 49) : RGB(255, 255, 255);
  hot = dark ? RGB(59, 62, 68) : RGB(228, 232, 239);
  edge = dark ? RGB(65, 68, 74) : RGB(220, 224, 232);
  fg = dark ? RGB(248, 249, 252) : RGB(25, 29, 37);
  muted = dark ? RGB(182, 187, 199) : RGB(87, 95, 111);
  accent = dark ? RGB(152, 194, 255) : RGB(26, 91, 208);
  onaccent = dark ? RGB(14, 37, 70) : RGB(255, 255, 255);
  green = dark ? RGB(108, 214, 169) : RGB(13, 120, 77);
  warn = dark ? RGB(255, 194, 117) : RGB(149, 71, 3);
  if (high) {
    bg = card = GetSysColor(COLOR_WINDOW);
    fg = edge = green = warn = muted = GetSysColor(COLOR_WINDOWTEXT);
    hot = bg;
    accent = GetSysColor(COLOR_HIGHLIGHT);
    onaccent = GetSysColor(COLOR_HIGHLIGHTTEXT);
  }
}
static HFONT font(int sz, int wt, LPCWSTR name) {
  return CreateFontW(-px(sz), 0, 0, 0, wt, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                     0, 0, CLEARTYPE_QUALITY, 0, name);
}
static void fonts(void) {
  DeleteObject(strong);
  DeleteObject(icons);
  DeleteObject(mini);
  strong = font(14, 600, L"Segoe UI");
  icons = font(23, 400, L"Segoe MDL2 Assets");
  mini = font(18, 400, L"Segoe MDL2 Assets");
}
static void fill(HDC dc, RECT r, COLORREF c) {
  SetDCBrushColor(dc, c);
  FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
}
static COLORREF blend(COLORREF a, COLORREF b, int n) {
  return RGB((GetRValue(a) * (16 - n) + GetRValue(b) * n) / 16,
             (GetGValue(a) * (16 - n) + GetGValue(b) * n) / 16,
             (GetBValue(a) * (16 - n) + GetBValue(b) * n) / 16);
}
// Rasterize four mirrored corners with 4x4 coverage, keeping text at native
// DPI.
static void roundbox(HDC dc, RECT r, int radius, COLORREF c, COLORREF border) {
  int rad = min(px(radius), min(r.right - r.left, r.bottom - r.top) / 2);
  COLORREF base = GetPixel(dc, r.left, r.top);
  RECT inner = r;
  fill(dc, r, border);
  InflateRect(&inner, -1, -1);
  fill(dc, inner, c);
  for (int x = 0; x < rad; x++)
    for (int y = 0; y < rad; y++) {
      int outer = 0, in = 0;
      for (int i = 1; i < 8; i += 2)
        for (int j = 1; j < 8; j += 2) {
          int a = 8 * (rad - x) - i, b = 8 * (rad - y) - j, d = a * a + b * b;
          outer += d <= 64 * rad * rad;
          in += d <= 64 * (rad - 1) * (rad - 1);
        }
      COLORREF col = blend(blend(base, border, outer), c, in);
      SetPixelV(dc, r.left + x, r.top + y, col);
      SetPixelV(dc, r.right - 1 - x, r.top + y, col);
      SetPixelV(dc, r.left + x, r.bottom - 1 - y, col);
      SetPixelV(dc, r.right - 1 - x, r.bottom - 1 - y, col);
    }
}
static void text(HDC dc, HFONT f, LPCWSTR s, int x, int y, int w, int h,
                 COLORREF c, UINT align) {
  RECT r = box(x, y, w, h);
  SelectObject(dc, f);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, c);
  DrawTextW(dc, s, -1, &r,
            DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS | align);
}
static int channel(DWORD map, int i) { return (map >> (8 * i)) & 255; }
static int conflict(void) {
  return channel(draft, 0) == channel(draft, 2) ||
         channel(draft, 1) == channel(draft, 3);
}
static void position(void);
static HWND tips;
static WCHAR hints[16][128];
static int pos[][4] = {{154, 65, 58, 38}, {83, 65, 58, 38},   {12, 65, 58, 38},
                       {65, 156, 42, 34}, {116, 156, 42, 34}, {80, 46, 54, 38},
                       {80, 94, 54, 38},  {148, 46, 54, 38},  {148, 94, 54, 38},
                       {12, 156, 42, 34}, {169, 156, 42, 34}, {11, 8, 97, 44},
                       {116, 8, 97, 44},  {80, 6, 54, 36},    {148, 6, 54, 36}};
static LPCWSTR names[] = {L"Device channels and settings",
                          L"Switch both to MacBook",
                          L"Automatic sync",
                          L"Start at sign-in",
                          L"Quit Tandem",
                          L"Keyboard · Windows",
                          L"Mouse · Windows",
                          L"Keyboard · MacBook",
                          L"Mouse · MacBook",
                          L"Back without saving",
                          L"Save channels",
                          L"MX Keys S",
                          L"MX Master 3",
                          L"Windows",
                          L"MacBook"};
static void device(HDC dc, int role, int x) {
  int v = values[role];
  COLORREF ink = v == 2 ? warn : v < 3 ? edge : fg;
  text(dc, icons, role ? L"\xE962" : L"\xE765", x, 8, 32, 44, ink, DT_CENTER);
  int left = x + 42;
  if (v >= 10) {
    int pct = v - 10;
    COLORREF c = pct <= 20 ? warn : muted;
    roundbox(dc, box(left, 24, 26, 12), 3, bg, c);
    roundbox(dc, box(left + 27, 28, 2, 4), 1, c, c);
    if (pct) {
      int width = max(2, MulDiv(22, pct, 100));
      roundbox(dc, box(left + 2, 26, width, 8), 1, c, c);
    }
  } else
    text(dc, mini,
         v == 2   ? L"\xE7BA"
         : v == 3 ? L"\xE73E"
                  : L"\xE711",
         left, 8, 26, 44, ink, DT_CENTER);
}
static void paint(HDC dc) {
  fill(dc, box(0, 0, W, H), bg);
  if (!edit) {
    device(dc, 0, 22);
    device(dc, 1, 133);
    fill(dc, box(112, 21, 1, 18), edge);
    fill(dc, box(16, 56, 192, 1), edge);
  } else {
    text(dc, icons, L"\xE7F4", 80, 6, 54, 36, muted, DT_CENTER);
    text(dc, icons, L"\xE770", 148, 6, 54, 36, muted, DT_CENTER);
    text(dc, icons, L"\xE765", 17, 46, 44, 38, fg, DT_CENTER);
    text(dc, icons, L"\xE962", 17, 94, 44, 38, fg, DT_CENTER);
    fill(dc, box(16, 144, 192, 1), edge);
  }
}
static void drawButton(DRAWITEMSTRUCT *b) {
  int i = b->CtlID - 100, w = pos[i][2], h = pos[i][3];
  HDC dc = b->hDC;
  RECT r = box(0, 0, w, h);
  int over = hover == i || (b->itemState & ODS_SELECTED);
  int enabled = !(b->itemState & ODS_DISABLED);
  int active = (i == 2 && !paused) || (i == 3 && startup) || i == 10;
  COLORREF tint = high ? accent : blend(bg, accent, dark ? 3 : 2);
  COLORREF surface = over ? hot : active && enabled ? tint : bg;
  COLORREF ink = !enabled ? edge
                 : active ? (high ? onaccent : accent)
                 : over   ? fg
                          : muted;
  fill(dc, b->rcItem, bg);
  if (i >= 5 && i <= 8) {
    WCHAR s[2] = {(WCHAR)('0' + channel(draft, i - 5)), 0};
    int bad = channel(draft, i - 5) == channel(draft, (i - 5) ^ 2);
    roundbox(dc, r, 9, over ? hot : card, bad ? warn : edge);
    text(dc, strong, s, 0, 0, w, h, bad ? warn : fg, DT_CENTER);
  } else {
    LPCWSTR glyphs[] = {L"\xE713", L"\xE8AB", L"\xE895", L"\xE823",
                        L"\xE7E8", 0,         0,         0,
                        0,         L"\xE72B", L"\xE73E"};
    if (over || active || i == 1) {
      if (i == 1 && !over)
        surface = card;
      if (active && over)
        surface = high ? accent : blend(tint, accent, 2);
      roundbox(dc, r, 10, surface, surface);
    }
    if (i == 1 && enabled)
      ink = values[3] ? warn : fg;
    if (message[0] && (i == 0 || i == 10))
      ink = warn;
    text(dc, mini, i == 1 && values[2] ? L"\xE895" : glyphs[i], 0, 0, w, h, ink,
         DT_CENTER);
  }
  if ((b->itemState & ODS_FOCUS) && !(b->itemState & ODS_NOFOCUSRECT)) {
    InflateRect(&r, -3, -3);
    DrawFocusRect(dc, &r);
  }
}
static void tooltip(int i, int init) {
  TOOLINFOW t = {0};
  t.cbSize = sizeof(t);
  t.hwnd = win;
  t.uFlags = TTF_SUBCLASS;
  t.uId = i + 1;
  t.lpszText = hints[i];
  int *p = pos[i];
  t.rect = box(p[0], p[1], p[2], p[3]);
  if (i < 11) {
    t.uFlags |= TTF_IDISHWND;
    t.uId = (UINT_PTR)buttons[i];
  } else if ((i >= 13) != edit)
    SetRectEmpty(&t.rect);
  SendMessageW(tips, init ? TTM_ADDTOOLW : TTM_SETTOOLINFOW, 0, (LPARAM)&t);
}
static void update(void) {
  for (int i = 0; i < 4; i++)
    values[i] = snapshot(i);
  EnableWindow(buttons[1], values[0] >= 3 && values[1] >= 3 && !values[2]);
  EnableWindow(buttons[10], !conflict() && !values[2]);
  for (int i = 0; i < 15; i++) {
    WCHAR *s = hints[i];
    StringCchCopyW(s, 128, names[i]);
    if (i == 2 || i == 3)
      StringCchPrintfW(s, 128, L"%s · %s", names[i],
                       (i == 2 ? !paused : startup) ? L"On" : L"Off");
    if (i == 1 && values[3])
      StringCchCopyW(s, 128, L"Switch failed · Check both channels");
    if (i >= 5 && i <= 8)
      StringCchPrintfW(s, 128, L"%s · %d · Click to cycle", names[i],
                       channel(draft, i - 5));
    if (i == 11 || i == 12) {
      int j = i - 11, v = values[j];
      WCHAR battery[32];
      if (v >= 10)
        StringCchPrintfW(battery, 32, L"%d%%", v - 10);
      else
        StringCchCopyW(battery, 32,
                       v == 3   ? L"Connected"
                       : v == 2 ? L"Check channel"
                                : L"Away");
      StringCchPrintfW(s, 128, L"%s · Channel %d · %s", names[i],
                       channel(channels, j), battery);
    }
    if (message[0] && (i == 0 || i == 10))
      StringCchCopyW(s, 128, message);
    if (i < 11)
      SetWindowTextW(buttons[i], s);
    tooltip(i, 0);
  }
  RedrawWindow(win, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
}
static void page(int settings) {
  SendMessageW(tips, TTM_POP, 0, 0);
  edit = settings;
  draft = channels;
  message[0] = 0;
  hover = -1;
  position();
  for (int i = 0; i < 11; i++)
    ShowWindow(buttons[i], (i >= 3) == edit ? SW_SHOWNA : SW_HIDE);
  update();
  SetFocus(win);
}
static void tray(DWORD op) {
  int light =
      pref(L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
           L"SystemUsesLightTheme", 1);
  ni.cbSize = sizeof(ni);
  ni.hWnd = win;
  ni.uID = 1;
  ni.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
  ni.uCallbackMessage = CALLBACK_TRAY;
  ni.hIcon = LoadImageW(inst, MAKEINTRESOURCEW(light ? 3 : 2), IMAGE_ICON,
                        GetSystemMetrics(SM_CXSMICON),
                        GetSystemMetrics(SM_CYSMICON), LR_SHARED);
  StringCchCopyW(ni.szTip, COUNT(ni.szTip),
                 paused ? L"Tandem  •  Sync paused"
                        : L"Tandem  •  Keyboard and mouse");
  Shell_NotifyIconW(op, &ni);
}
static void position(void) {
  NOTIFYICONIDENTIFIER id = {0};
  id.cbSize = sizeof(id);
  id.hWnd = win;
  id.uID = 1;
  RECT anchor = {0};
  if (FAILED(Shell_NotifyIconGetRect(&id, &anchor))) {
    POINT p;
    GetCursorPos(&p);
    anchor.left = anchor.right = p.x;
    anchor.top = anchor.bottom = p.y;
  }
  MONITORINFO m = {0};
  m.cbSize = sizeof(m);
  GetMonitorInfoW(MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST), &m);
  RECT a = m.rcWork;
  int x = min(a.right - px(W + 12),
              max(a.left + px(12), (anchor.left + anchor.right - px(W)) / 2));
  int y = (anchor.top < (a.top + a.bottom) / 2) ? a.top + px(12)
                                                : a.bottom - px(H + 12);
  SetWindowPos(win, HWND_TOPMOST, x, y, px(W), px(H), SWP_NOACTIVATE);
}
static void popup(int settings) {
  theme();
  fonts();
  page(settings);
  ShowWindow(win, SW_SHOW);
  if (!IsWindowVisible(win))
    ShowWindow(win, SW_SHOW);
  RedrawWindow(win, NULL, NULL,
               RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
  SetForegroundWindow(win);
  SetFocus(win);
  SetTimer(win, 1, 650, NULL);
  SetTimer(win, 2, 100, NULL);
}
static void toggleStartup(void) {
  WCHAR path[1024], cmd[1100];
  GetModuleFileNameW(NULL, path, 1024);
  StringCchPrintfW(cmd, 1100, L"\"%s\"", path);
  LONG error =
      startup ? RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN, L"Tandem")
              : RegSetKeyValueW(HKEY_CURRENT_USER, RUN, L"Tandem", REG_SZ, cmd,
                                (DWORD)((wcslen(cmd) + 1) * sizeof(WCHAR)));
  if (error == ERROR_SUCCESS || error == ERROR_FILE_NOT_FOUND)
    startup = !startup;
  else
    StringCchCopyW(message, 120, L"Couldn’t update startup");
}
static void click(int i) {
  message[0] = 0;
  if (i == 0) {
    page(1);
    return;
  }
  if (i == 1) {
    manual();
  }
  if (i == 2) {
    if (save(L"Paused", !paused)) {
      paused = !paused;
      configure(channels, paused);
      tray(NIM_MODIFY);
    } else
      StringCchCopyW(message, 120, L"Couldn’t save setting");
  }
  if (i == 3)
    toggleStartup();
  if (i == 4) {
    DestroyWindow(win);
    return;
  }
  if (i >= 5 && i <= 8) {
    int shift = 8 * (i - 5);
    draft = (draft & ~(255u << shift)) |
            ((unsigned)(channel(draft, i - 5) % 3 + 1) << shift);
  }
  if (i == 9) {
    page(0);
    return;
  }
  if (i == 10 && !conflict()) {
    if (save(L"Channels", draft)) {
      channels = configure(draft, paused);
      page(0);
      return;
    }
    StringCchCopyW(message, 120, L"Couldn’t save channels");
  }
  update();
}
static LRESULT CALLBACK track(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                              UINT_PTR id, DWORD_PTR ctx) {
  (void)ctx;
  if (msg == WM_MOUSEMOVE && hover != (int)id) {
    TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, h, 0};
    TrackMouseEvent(&t);
    hover = (int)id;
    InvalidateRect(h, NULL, FALSE);
  }
  if (msg == WM_MOUSELEAVE) {
    if (hover == (int)id)
      hover = -1;
    InvalidateRect(h, NULL, FALSE);
  }
  if (msg == WM_SETCURSOR) {
    SetCursor(LoadCursorW(NULL, IDC_HAND));
    return TRUE;
  }
  return DefSubclassProc(h, msg, wp, lp);
}
static LRESULT CALLBACK procedure(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == recreated && recreated) {
    tray(NIM_ADD);
    return 0;
  }
  switch (msg) {
  case WM_DRAWITEM:
    drawButton((DRAWITEMSTRUCT *)lp);
    GdiFlush();
    return TRUE;
  case WM_ERASEBKGND:
    return TRUE;
  case WM_PAINT: {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    HDC back = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, px(W), px(H));
    HGDIOBJ old = SelectObject(back, bmp);
    paint(back);
    BitBlt(dc, 0, 0, px(W), px(H), back, 0, 0, SRCCOPY);
    SelectObject(back, old);
    DeleteObject(bmp);
    DeleteDC(back);
    EndPaint(hwnd, &ps);
    return 0;
  }
  case WM_COMMAND:
    if (LOWORD(wp) >= 100 && LOWORD(wp) <= 110 && HIWORD(wp) == BN_CLICKED)
      click(LOWORD(wp) - 100);
    if (LOWORD(wp) == IDCANCEL)
      ShowWindow(hwnd, SW_HIDE);
    return 0;
  case WM_SHOWWINDOW:
    if (!wp && tips)
      SendMessageW(tips, TTM_POP, 0, 0);
    if (!wp)
      KillTimer(hwnd, 1);
    break;
  case WM_SETTINGCHANGE:
    if (win) {
      theme();
      tray(NIM_MODIFY);
      InvalidateRect(win, NULL, FALSE);
    }
    break;
  case WM_DPICHANGED:
    dpi = HIWORD(wp);
    fonts();
    if (buttons[10]) {
      for (int i = 0; i < 11; i++) {
        int *p = pos[i];
        MoveWindow(buttons[i], px(p[0]), px(p[1]), px(p[2]), px(p[3]), TRUE);
      }
      position();
      if (tips)
        update();
    }
    return 0;
  case WM_TIMER:
    if (wp == 2) {
      KillTimer(win, 2);
      if (IsWindowVisible(win))
        RedrawWindow(win, NULL, NULL,
                     RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
      return 0;
    }
    for (int i = 0; i < 4; i++)
      if (values[i] != snapshot(i)) {
        update();
        break;
      }
    return 0;
  case WM_ACTIVATE:
    if (LOWORD(wp) == WA_INACTIVE && IsWindowVisible(hwnd)) {
      dismissed = GetTickCount64();
      ShowWindow(hwnd, SW_HIDE);
      KillTimer(hwnd, 1);
    }
    break;
  case SHOW:
    popup(wp == 3);
    return 0;
  case CALLBACK_TRAY:
    if (lp == WM_RBUTTONUP) {
      POINT p;
      GetCursorPos(&p);
      HMENU menu = CreatePopupMenu();
      AppendMenuW(menu, MF_STRING, 1, L"Open Tandem");
      AppendMenuW(menu, MF_STRING, 2, paused ? L"Resume sync" : L"Pause sync");
      AppendMenuW(menu, MF_STRING, 3, L"Device channels…");
      AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
      AppendMenuW(menu, MF_STRING, 4, L"Quit Tandem");
      SetForegroundWindow(win);
      int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x,
                                  p.y, 0, win, NULL);
      DestroyMenu(menu);
      PostMessageW(win, WM_NULL, 0, 0);
      if (choice == 1 || choice == 3)
        popup(choice == 3);
      if (choice == 2 || choice == 4)
        click(choice);
    } else if (lp == WM_LBUTTONUP || lp == NIN_KEYSELECT) {
      // Explorer may have already deactivated the popup on mouse-down.
      if (IsWindowVisible(win) || GetTickCount64() - dismissed < 300) {
        ShowWindow(win, SW_HIDE);
        dismissed = 0;
      } else
        popup(0);
    }
    return 0;
  case WM_SYSCOMMAND:
    if ((wp & 0xfff0) == SC_CLOSE) {
      ShowWindow(win, SW_HIDE);
      return 0;
    }
    break;
  case WM_CLOSE:
    DestroyWindow(hwnd);
    return 0;
  case WM_DESTROY:
    Shell_NotifyIconW(NIM_DELETE, &ni);
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}
int tray_main(int show) {
  HANDLE lock = CreateMutexW(NULL, FALSE, L"Local\\Tandem.Sync.2");
  if (GetLastError() == ERROR_ALREADY_EXISTS) {
    HWND other = FindWindowW(CLASS, NULL);
    if (other)
      PostMessageW(other, show == 2 ? WM_CLOSE : SHOW, show, 0);
    return 0;
  }
  if (!lock || show == 2)
    return 0;
  inst = GetModuleHandleW(NULL);
  paused = !!pref(PREF, L"Paused", 0);
  channels = configure(pref(PREF, L"Channels", 0), paused);
  DWORD bytes = 0;
  startup = RegGetValueW(HKEY_CURRENT_USER, RUN, L"Tandem", RRF_RT_REG_SZ, NULL,
                         NULL, &bytes) == 0;
  theme();
  dpi = GetDpiForSystem();
  fonts();
  WNDCLASSW wc = {0};
  wc.lpfnWndProc = procedure;
  wc.hInstance = inst;
  wc.lpszClassName = CLASS;
  wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
  wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
  if (!RegisterClassW(&wc))
    return 1;
  win = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_CONTROLPARENT,
                        CLASS, L"Tandem", WS_POPUP | WS_CLIPCHILDREN, 0, 0,
                        px(W), px(H), NULL, NULL, inst, NULL);
  if (!win)
    return 1;
  int corner = 2;
  DwmSetWindowAttribute(win, 33, &corner, sizeof(corner));
  static const int order[] = {2, 1, 0, 5, 7, 6, 8, 9, 3, 4, 10};
  for (int j = 0; j < 11; j++) {
    int i = order[j];
    int *p = pos[i];
    buttons[i] = CreateWindowExW(0, L"BUTTON", names[i],
                                 WS_CHILD | WS_TABSTOP | BS_OWNERDRAW, px(p[0]),
                                 px(p[1]), px(p[2]), px(p[3]), win,
                                 (HMENU)(INT_PTR)(100 + i), inst, NULL);
    SetWindowSubclass(buttons[i], track, i, 0);
  }
  tips = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL,
                         WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, CW_USEDEFAULT,
                         CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, win, NULL,
                         inst, NULL);
  SendMessageW(tips, TTM_SETDELAYTIME, TTDT_INITIAL, 520);
  for (int i = 0; i < 15; i++)
    tooltip(i, 1);
  recreated = RegisterWindowMessageW(L"TaskbarCreated");
  tray(NIM_ADD);
  begin_sync();
  if (show)
    popup(show == 3);
  MSG msg;
  while (GetMessageW(&msg, NULL, 0, 0) > 0) {
    if (msg.message == WM_KEYDOWN) {
      if (msg.wParam == VK_ESCAPE) {
        ShowWindow(win, SW_HIDE);
        continue;
      }
      if (msg.wParam == VK_TAB) {
        SetFocus(GetNextDlgTabItem(win, GetFocus() == win ? NULL : GetFocus(),
                                   GetKeyState(VK_SHIFT) < 0));
        continue;
      }
      if (msg.wParam == VK_RETURN && IsChild(win, GetFocus())) {
        SendMessageW(GetFocus(), BM_CLICK, 0, 0);
        continue;
      }
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return 0;
}

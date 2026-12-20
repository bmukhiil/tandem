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
#define W 348
#define H 388
static HWND win, buttons[12];
static HINSTANCE inst;
static int dpi = 96, edit, paused, startup, hover = -1, dark, high;
static DWORD channels, draft, values[4];
static UINT recreated;
static NOTIFYICONDATAW ni;
static COLORREF bg, fg, muted, card, edge, accent, onaccent, hot, green, warn;
static HFONT body, strong, small, headline, icons, mini;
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
  DeleteObject(body);
  DeleteObject(strong);
  DeleteObject(small);
  DeleteObject(headline);
  DeleteObject(icons);
  DeleteObject(mini);
  body = font(14, 400, L"Segoe UI");
  strong = font(14, 600, L"Segoe UI");
  small = font(12, 400, L"Segoe UI");
  headline = font(19, 600, L"Segoe UI");
  icons = font(20, 400, L"Segoe MDL2 Assets");
  mini = font(15, 400, L"Segoe MDL2 Assets");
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
static void device(HDC dc, int i, int y) {
  int state = values[i];
  WCHAR buf[80];
  text(dc, icons, i ? L"\xE962" : L"\xE765", 30, y, 24, 54, muted, DT_CENTER);
  text(dc, strong, i ? L"MX Master 3" : L"MX Keys S", 68, y + 7, 162, 20, fg,
       0);
  StringCchPrintfW(buf, COUNT(buf), L"Channel %d", channel(channels, i));
  text(dc, small, buf, 68, y + 27, 160, 18, muted, 0);
  if (state >= 10) {
    int pct = state - 10;
    COLORREF color = pct <= 20 ? warn : muted;
    StringCchPrintfW(buf, COUNT(buf), L"%d%%", pct);
    text(dc, body, buf, 222, y, 55, 54, color, DT_RIGHT);
    roundbox(dc, box(286, y + 21, 24, 12), 3, card, color);
    fill(dc, box(311, y + 25, 2, 4), color);
    if (pct)
      fill(dc, box(288, y + 23, (pct + 4) / 5, 8), color);
  } else
    text(dc, small,
         state == 3   ? L"Connected"
         : state == 2 ? L"Check channel"
                      : L"Away",
         218, y, 95, 54, state == 2 ? warn : muted, DT_RIGHT);
}
static int conflict(void) {
  return channel(draft, 0) == channel(draft, 2) ||
         channel(draft, 1) == channel(draft, 3);
}
static void paint(HDC dc) {
  fill(dc, box(0, 0, W, H), bg);
  if (!edit) {
    HICON logo = LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, px(26),
                            px(26), LR_SHARED);
    DrawIconEx(dc, px(19), px(17), logo, px(26), px(26), 0, NULL, DI_NORMAL);
    text(dc, headline, L"Tandem", 55, 10, 136, 38, fg, 0);
    roundbox(dc, box(16, 59, 316, 111), 10, card, edge);
    device(dc, 0, 60);
    fill(dc, box(68, 114, 246, 1), edge);
    device(dc, 1, 115);
    fill(dc, box(18, 331, 312, 1), edge);
    int ready = values[0] >= 3 && values[1] >= 3;
    COLORREF dot = paused ? muted : ready ? green : warn;
    roundbox(dc, box(22, 356, 8, 8), 4, dot, dot);
    LPCWSTR s = paused  ? L"Sync paused"
                : ready ? L"Ready on Windows"
                        : L"Waiting for devices";
    if (values[3])
      s = L"Switch failed. Check channels.";
    if (message[0])
      s = message;
    text(dc, small, s, 39, 340, 204, 39, muted, 0);
  } else {
    text(dc, headline, L"Device channels", 20, 11, 290, 38, fg, 0);
    text(dc, body, L"Match each device’s Easy-Switch numbers.", 20, 51, 312, 24,
         muted, 0);
    roundbox(dc, box(16, 91, 316, 162), 10, card, edge);
    text(dc, small, L"Windows", 158, 97, 76, 33, muted, DT_CENTER);
    text(dc, small, L"MacBook", 242, 97, 76, 33, muted, DT_CENTER);
    text(dc, strong, L"MX Keys S", 31, 134, 124, 48, fg, 0);
    text(dc, strong, L"MX Master 3", 31, 192, 124, 48, fg, 0);
    fill(dc, box(30, 186, 285, 1), edge);
    text(dc, small,
         conflict() ? L"Choose different channels in each row."
                    : L"Select a number to cycle through 1, 2 and 3.",
         20, 265, 315, 20, conflict() ? warn : muted, 0);
    text(dc, small,
         message[0] ? message : L"Use the same settings on both computers.", 20,
         287, 315, 20, muted, 0);
    text(dc, small, L"Tandem  0.2.0", 20, 337, 117, 34, muted, 0);
  }
}
static LPCWSTR names[] = {L"Device channels",
                          L"Switch to MacBook",
                          L"Automatic sync",
                          L"Start at sign-in",
                          L"Quit",
                          L"Keyboard Windows",
                          L"Mouse Windows",
                          L"Keyboard MacBook",
                          L"Mouse MacBook",
                          L"Cancel",
                          L"Save"};
static int pos[][4] = {
    {290, 11, 42, 38},  {16, 184, 316, 43}, {16, 239, 316, 42},
    {16, 281, 316, 42}, {250, 340, 82, 39}, {166, 140, 60, 36},
    {166, 198, 60, 36}, {250, 140, 60, 36}, {250, 198, 60, 36},
    {144, 336, 86, 36}, {238, 336, 94, 36}};
static void drawButton(DRAWITEMSTRUCT *b) {
  int i = b->CtlID - 100, w = pos[i][2], h = pos[i][3];
  HDC dc = b->hDC;
  int over = hover == i || (b->itemState & ODS_SELECTED),
      enabled = !(b->itemState & ODS_DISABLED);
  RECT r = box(0, 0, w, h);
  int number = i >= 5 && i <= 8;
  fill(dc, b->rcItem, number ? card : bg);
  if (i == 1 || i == 10) {
    COLORREF c = enabled ? accent : card;
    if (over && enabled)
      c = dark ? RGB(175, 207, 255) : RGB(19, 75, 180);
    if (b->itemState & ODS_SELECTED)
      c = dark ? RGB(128, 171, 238) : RGB(16, 66, 161);
    roundbox(dc, r, 8, c, enabled ? c : edge);
    text(dc, strong, i == 1 && values[2] ? L"Switching…" : names[i], 0, 0, w, h,
         enabled ? onaccent : muted, DT_CENTER);
    if (i == 1)
      text(dc, mini, L"\xE72A", w - 38, 0, 28, h, enabled ? onaccent : muted,
           DT_CENTER);
  } else if (number) {
    WCHAR s[3] = {(WCHAR)('0' + channel(draft, i - 5)), 0};
    roundbox(dc, r, 7, over ? hot : bg, conflict() ? warn : edge);
    text(dc, strong, s, 0, 0, w, h, fg, DT_CENTER);
  } else {
    if (over || i == 9)
      roundbox(dc, r, 7, over ? hot : card, over ? hot : edge);
    if (i == 0)
      text(dc, icons, L"\xE713", 0, 0, w, h, fg, DT_CENTER);
    else if (i == 2 || i == 3) {
      int on = i == 2 ? !paused : startup;
      text(dc, mini, i == 2 ? L"\xE895" : L"\xE823", 6, 0, 28, h, muted,
           DT_CENTER);
      text(dc, body, names[i], 43, 0, 203, h, fg, 0);
      roundbox(dc, box(266, 11, 40, 20), 10,
               on     ? accent
               : over ? hot
                      : bg,
               on ? accent : muted);
      COLORREF thumb = on ? onaccent : muted;
      roundbox(dc, box(on ? 289 : 270, 15, 12, 12), 6, thumb, thumb);
    } else {
      if (i == 4)
        text(dc, mini, L"\xE7E8", 5, 0, 23, h, muted, DT_CENTER);
      text(dc, body, names[i], i == 4 ? 19 : 0, 0, i == 4 ? w - 19 : w, h,
           i == 4 ? muted : fg, DT_CENTER);
    }
  }
  if ((b->itemState & ODS_FOCUS) && !(b->itemState & ODS_NOFOCUSRECT)) {
    InflateRect(&r, -3, -3);
    DrawFocusRect(dc, &r);
  }
}
static void update(void) {
  for (int i = 0; i < 4; i++)
    values[i] = snapshot(i);
  EnableWindow(buttons[1], values[0] >= 3 && values[1] >= 3 && !values[2]);
  EnableWindow(buttons[10], !conflict() && !values[2]);
  for (int i = 2; i <= 8; i++) {
    if (i == 4)
      continue;
    WCHAR s[100];
    if (i < 4)
      StringCchPrintfW(s, 100, L"%s, %s", names[i],
                       (i == 2 ? !paused : startup) ? L"on" : L"off");
    else
      StringCchPrintfW(s, 100, L"%s, channel %d", names[i],
                       channel(draft, i - 5));
    SetWindowTextW(buttons[i], s);
  }
  RedrawWindow(win, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
}
static void page(int settings) {
  edit = settings;
  draft = channels;
  message[0] = 0;
  hover = -1;
  for (int i = 0; i < 11; i++)
    ShowWindow(buttons[i], (i >= 5) == edit ? SW_SHOWNA : SW_HIDE);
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
  position();
  page(settings);
  ShowWindow(win, SW_SHOW);
  ShowWindow(win, SW_SHOW);
  SetForegroundWindow(win);
  SetFocus(win);
  SetTimer(win, 1, 650, NULL);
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
    if (buttons[0]) {
      for (int i = 0; i < 11; i++) {
        int *p = pos[i];
        MoveWindow(buttons[i], px(p[0]), px(p[1]), px(p[2]), px(p[3]), TRUE);
      }
      position();
    }
    return 0;
  case WM_TIMER:
    for (int i = 0; i < 4; i++)
      if (values[i] != snapshot(i)) {
        update();
        break;
      }
    return 0;
  case WM_ACTIVATE:
    if (LOWORD(wp) == WA_INACTIVE) {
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
    } else if (lp == WM_LBUTTONUP || lp == NIN_KEYSELECT)
      popup(0);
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
  for (int i = 0; i < 11; i++) {
    int *p = pos[i];
    buttons[i] = CreateWindowExW(0, L"BUTTON", names[i],
                                 WS_CHILD | WS_TABSTOP | BS_OWNERDRAW, px(p[0]),
                                 px(p[1]), px(p[2]), px(p[3]), win,
                                 (HMENU)(INT_PTR)(100 + i), inst, NULL);
    SetWindowSubclass(buttons[i], track, i, 0);
  }
  recreated = RegisterWindowMessageW(L"TaskbarCreated");
  tray(NIM_ADD);
  begin_sync();
  if (show)
    popup(show == 3);
  MSG msg;
  while (GetMessageW(&msg, NULL, 0, 0) > 0) {
    if (msg.message == WM_KEYDOWN) {
      if (msg.wParam == VK_ESCAPE) {
        if (edit)
          page(0);
        else
          ShowWindow(win, SW_HIDE);
        continue;
      }
      if (msg.wParam == VK_TAB) {
        SetFocus(GetNextDlgTabItem(win, GetFocus() == win ? NULL : GetFocus(),
                                   GetKeyState(VK_SHIFT) < 0));
        continue;
      }
      if (msg.wParam == VK_RETURN && GetFocus() != win) {
        SendMessageW(GetFocus(), BM_CLICK, 0, 0);
        continue;
      }
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return 0;
}

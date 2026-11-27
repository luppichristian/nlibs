/*
MIT License

Copyright (c) 2026 Christian Luppi

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// =========================================================================================
// DECLARATIONS (HEADER)
// =========================================================================================

// Can be overridden to modify the definition of functions.
#ifndef TERM_API
#  define TERM_API
#endif

// Allocation hooks. Override before including term.h in the implementation unit.
// TERM_MALLOC(size) returns uninitialized memory.
// TERM_CALLOC(count, size) returns zero-initialized memory.
// TERM_FREE(ptr) releases memory (including when ptr is NULL).
// Use compatible hooks so every allocated pointer can be freed with TERM_FREE.
#ifndef TERM_MALLOC
#  define TERM_MALLOC(size) malloc((size))
#endif
#ifndef TERM_CALLOC
#  define TERM_CALLOC(count, size) calloc((count), (size))
#endif
#ifndef TERM_FREE
#  define TERM_FREE(ptr) free((ptr))
#endif

#include <stdbool.h>
#include <stdint.h>
#include <wchar.h>

// Colors are packed as 0xRRGGBBAA.
typedef uint32_t term_color_t;

#define TERM_RGBA(r, g, b, a)                                                  \
  ((((term_color_t)(r) & 0xffu) << 24) | (((term_color_t)(g) & 0xffu) << 16) | \
   (((term_color_t)(b) & 0xffu) << 8) | ((term_color_t)(a) & 0xffu))

// Keymods, can be acquired with term_keymods()
#define TERM_KEY_MOD_SHIFT 0x10000000
#define TERM_KEY_MOD_ALT   0x20000000
#define TERM_KEY_MOD_CTRL  0x40000000
#define TERM_KEY_MOD_MASK  (TERM_KEY_MOD_SHIFT | TERM_KEY_MOD_ALT | TERM_KEY_MOD_CTRL)

// Special keys
#define TERM_KEY_NONE         0
#define TERM_KEY_ESCAPE       27
#define TERM_KEY_BACKSPACE    8
#define TERM_KEY_ENTER        13
#define TERM_KEY_TAB          9
#define TERM_KEY_SPECIAL_BASE 0x00110000
#define TERM_KEY_INSERT       (TERM_KEY_SPECIAL_BASE + 1)
#define TERM_KEY_DELETE       (TERM_KEY_SPECIAL_BASE + 2)
#define TERM_KEY_HOME         (TERM_KEY_SPECIAL_BASE + 3)
#define TERM_KEY_END          (TERM_KEY_SPECIAL_BASE + 4)
#define TERM_KEY_PAGEUP       (TERM_KEY_SPECIAL_BASE + 5)
#define TERM_KEY_PAGEDOWN     (TERM_KEY_SPECIAL_BASE + 6)
#define TERM_KEY_LEFT         (TERM_KEY_SPECIAL_BASE + 7)
#define TERM_KEY_RIGHT        (TERM_KEY_SPECIAL_BASE + 8)
#define TERM_KEY_UP           (TERM_KEY_SPECIAL_BASE + 9)
#define TERM_KEY_DOWN         (TERM_KEY_SPECIAL_BASE + 10)
#define TERM_KEY_F1           (TERM_KEY_SPECIAL_BASE + 11)
#define TERM_KEY_F2           (TERM_KEY_SPECIAL_BASE + 12)
#define TERM_KEY_F3           (TERM_KEY_SPECIAL_BASE + 13)
#define TERM_KEY_F4           (TERM_KEY_SPECIAL_BASE + 14)
#define TERM_KEY_F5           (TERM_KEY_SPECIAL_BASE + 15)
#define TERM_KEY_F6           (TERM_KEY_SPECIAL_BASE + 16)
#define TERM_KEY_F7           (TERM_KEY_SPECIAL_BASE + 17)
#define TERM_KEY_F8           (TERM_KEY_SPECIAL_BASE + 18)
#define TERM_KEY_F9           (TERM_KEY_SPECIAL_BASE + 19)
#define TERM_KEY_F10          (TERM_KEY_SPECIAL_BASE + 20)
#define TERM_KEY_F11          (TERM_KEY_SPECIAL_BASE + 21)
#define TERM_KEY_F12          (TERM_KEY_SPECIAL_BASE + 22)
#define TERM_KEY_RESIZE       (TERM_KEY_SPECIAL_BASE + 23)

/*
Platform requirements:

[Win32]:
requires a Windows console with input/output handles that support
console modes, and output must support virtual terminal escape sequences.

[Unix/Linux]:
requires stdin/stdout to be attached to a TTY, termios raw mode
support, ANSI escape sequence support, and SIGWINCH/ioctl(TIOCGWINSZ) for
resize handling.
*/

// Initializes terminal state and switches the console into raw rendering mode.
TERM_API bool term_init(void);
// Restores the console state and releases all terminal resources.
TERM_API void term_quit(void);

// Returns the current terminal width in character cells.
TERM_API int term_width(void);
// Returns the current terminal height in character cells.
TERM_API int term_height(void);
// Returns the terminal's default foreground color.
TERM_API term_color_t term_default_fg(void);
// Returns the terminal's default background color.
TERM_API term_color_t term_default_bg(void);

// Returns the next key if one is available, or TERM_KEY_NONE otherwise.
TERM_API int term_poll(void);
// Waits until a key or resize event is available and returns it.
TERM_API int term_wait(void);
// Returns modifier bits for the most recent key returned by term_poll() or term_wait().
TERM_API int term_keymods(void);

// Fills the back buffer with blank cells using the terminal default colors.
TERM_API void term_clear(void);
// Writes a single character into the back buffer at the given position.
TERM_API void term_put(int x, int y, wchar_t ch, term_color_t fg, term_color_t bg);
// Writes a null-terminated string into the back buffer starting at the given
// position.
TERM_API void term_write(int x, int y, const wchar_t* text, term_color_t fg, term_color_t bg);
// Flushes the back buffer to the terminal display.
TERM_API void term_render(void);

// =========================================================================================
// IMPLEMENTATION
// =========================================================================================

#ifdef TERM_IMPLEMENTATION

#  include <stdarg.h>
#  include <stdio.h>
#  include <stdlib.h>
#  include <string.h>

#  ifdef _WIN32
#    ifndef _WIN32_WINNT
#      define _WIN32_WINNT 0x0600
#    endif
#    ifndef WIN32_LEAN_AND_MEAN
#      define WIN32_LEAN_AND_MEAN
#    endif
#    include <Windows.h>
#    ifndef CONSOLE_READ_NOWAIT
#      define CONSOLE_READ_NOWAIT 0x0002
#    endif
#  elif defined(__unix__) || defined(__unix) || defined(__APPLE__)
#    include <errno.h>
#    include <fcntl.h>
#    include <poll.h>
#    include <signal.h>
#    include <sys/ioctl.h>
#    include <termios.h>
#    include <unistd.h>
#  else
#    error "term.h: unsupported platform"
#  endif

typedef struct term_cell_t {
  wchar_t ch;
  term_color_t fg;
  term_color_t bg;
} term_cell_t;

typedef struct term_state_t {
  bool active;
  term_color_t defaultFg;
  term_color_t defaultBg;
  int width;
  int height;
  int lastKeyMods;
  term_cell_t* cells;
  term_cell_t* oldCells;
  char* outBuffer;
  size_t outBufferSize;
  size_t outBufferCount;

#  ifdef _WIN32
  HANDLE in;
  HANDLE out;
  DWORD oldInMode;
  DWORD oldOutMode;
  bool hasOldInMode;
  bool hasOldOutMode;
  wchar_t pendingHighSurrogate;
#  else
  int inFd;
  int outFd;
  struct termios oldTermios;
  int oldFlags;
  void (*oldWinchHandler)(int);
  bool hasOldTermios;
  bool hasOldFlags;
  bool hasOldWinchHandler;
  unsigned char inBuffer[256];
  int inBufferStart;
  int inBufferCount;
#  endif
} term_state_t;

static term_state_t gTerm;

#  ifdef _WIN32
static volatile LONG gTermResizePending = 0;
#  else
static volatile sig_atomic_t gTermResizePending = 0;
#  endif

static int term_key_ctrl_base(int value) {
  if (value >= 1 && value <= 26)
    return 'a' + value - 1;

  switch (value) {
    case 0:
      return ' ';
    case 28:
      return '\\';
    case 29:
      return ']';
    case 30:
      return '^';
    case 31:
      return '_';
    default:
      return TERM_KEY_NONE;
  }
}

static int term_set_keymods(int key, int mods) {
  gTerm.lastKeyMods = (key == TERM_KEY_NONE) ? 0 : (mods & TERM_KEY_MOD_MASK);
  return key;
}

static term_color_t term_fallback_default_fg(void) {
  return TERM_RGBA(255, 255, 255, 255);
}

static term_color_t term_fallback_default_bg(void) {
  return TERM_RGBA(0, 0, 0, 255);
}

static void term_free_buffs(void) {
  TERM_FREE(gTerm.cells);
  TERM_FREE(gTerm.oldCells);
  TERM_FREE(gTerm.outBuffer);
  gTerm.cells = NULL;
  gTerm.oldCells = NULL;
  gTerm.outBuffer = NULL;
  gTerm.outBufferSize = 0;
  gTerm.outBufferCount = 0;
}

static bool term_alloc_buff(int width, int height) {
  if (width <= 0 || height <= 0)
    return false;

  if ((size_t)width > SIZE_MAX / (size_t)height)
    return false;

  size_t count = (size_t)width * (size_t)height;
  if (count > SIZE_MAX / sizeof(term_cell_t) || count > (SIZE_MAX - 4096u) / 80u)
    return false;

  size_t outBufferSize = count * 80u + 4096u;
  term_cell_t* cells = (term_cell_t*)TERM_CALLOC(count, sizeof(term_cell_t));
  term_cell_t* oldCells = (term_cell_t*)TERM_CALLOC(count, sizeof(term_cell_t));
  char* outBuffer = (char*)TERM_MALLOC(outBufferSize);
  if (!cells || !oldCells || !outBuffer) {
    TERM_FREE(cells);
    TERM_FREE(oldCells);
    TERM_FREE(outBuffer);
    return false;
  }

  for (size_t i = 0; i < count; ++i) {
    cells[i].ch = L' ';
    cells[i].fg = gTerm.defaultFg;
    cells[i].bg = gTerm.defaultBg;
    oldCells[i].ch = 0;
    oldCells[i].fg = gTerm.defaultFg;
    oldCells[i].bg = gTerm.defaultBg;
  }

  term_free_buffs();
  gTerm.cells = cells;
  gTerm.oldCells = oldCells;
  gTerm.outBuffer = outBuffer;
  gTerm.outBufferSize = outBufferSize;
  gTerm.width = width;
  gTerm.height = height;
  return true;
}

static void term_append(const char* text) {
  size_t len = strlen(text);
  if (gTerm.outBufferCount > gTerm.outBufferSize ||
      len > gTerm.outBufferSize - gTerm.outBufferCount)
    return;
  memcpy(gTerm.outBuffer + gTerm.outBufferCount, text, len);
  gTerm.outBufferCount += len;
}

static void term_appendf(const char* fmt, ...) {
  if (gTerm.outBufferCount >= gTerm.outBufferSize)
    return;

  va_list args;
  va_start(args, fmt);
  size_t available = gTerm.outBufferSize - gTerm.outBufferCount;
  int written = vsnprintf(gTerm.outBuffer + gTerm.outBufferCount, available, fmt, args);
  va_end(args);
  if (written > 0 && (size_t)written < available)
    gTerm.outBufferCount += (size_t)written;
}

static void term_append_color_fg(term_color_t color) {
  if (color == gTerm.defaultFg) {
    term_append("\x1b[39m");
    return;
  }
  unsigned r = (unsigned)((color >> 24) & 0xffu);
  unsigned g = (unsigned)((color >> 16) & 0xffu);
  unsigned b = (unsigned)((color >> 8) & 0xffu);
  term_appendf("\x1b[38;2;%u;%u;%um", r, g, b);
}

static void term_append_color_bg(term_color_t color) {
  if (color == gTerm.defaultBg) {
    term_append("\x1b[49m");
    return;
  }
  unsigned r = (unsigned)((color >> 24) & 0xffu);
  unsigned g = (unsigned)((color >> 16) & 0xffu);
  unsigned b = (unsigned)((color >> 8) & 0xffu);
  term_appendf("\x1b[48;2;%u;%u;%um", r, g, b);
}

static int term_encode_utf8(uint32_t codepoint, char bytes[4]) {
  if ((codepoint >= 0xd800u && codepoint <= 0xdfffu) || codepoint > 0x10ffffu)
    codepoint = 0xfffdu;

  if (codepoint <= 0x7fu) {
    bytes[0] = (char)codepoint;
    return 1;
  }
  if (codepoint <= 0x7ffu) {
    bytes[0] = (char)(0xc0u | (codepoint >> 6));
    bytes[1] = (char)(0x80u | (codepoint & 0x3fu));
    return 2;
  }
  if (codepoint <= 0xffffu) {
    bytes[0] = (char)(0xe0u | (codepoint >> 12));
    bytes[1] = (char)(0x80u | ((codepoint >> 6) & 0x3fu));
    bytes[2] = (char)(0x80u | (codepoint & 0x3fu));
    return 3;
  }
  bytes[0] = (char)(0xf0u | (codepoint >> 18));
  bytes[1] = (char)(0x80u | ((codepoint >> 12) & 0x3fu));
  bytes[2] = (char)(0x80u | ((codepoint >> 6) & 0x3fu));
  bytes[3] = (char)(0x80u | (codepoint & 0x3fu));
  return 4;
}

static void term_append_utf8(wchar_t ch) {
  char bytes[4];
  uint32_t codepoint = ch < 0 ? 0xfffdu : (uint32_t)ch;
  int count = term_encode_utf8(codepoint, bytes);
  if (gTerm.outBufferCount > gTerm.outBufferSize ||
      (size_t)count > gTerm.outBufferSize - gTerm.outBufferCount)
    return;
  memcpy(gTerm.outBuffer + gTerm.outBufferCount, bytes, (size_t)count);
  gTerm.outBufferCount += (size_t)count;
}

// =========================================================================================
// PLATFORM BACKENDS
// =========================================================================================

#  ifdef _WIN32

typedef BOOL(WINAPI* term_readconsoleinputexw_fn)(HANDLE, PINPUT_RECORD, DWORD, LPDWORD, WORD);

static int term_mods_from_control_state(DWORD state) {
  int mods = 0;
  if (state & SHIFT_PRESSED)
    mods |= TERM_KEY_MOD_SHIFT;
  if (state & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED))
    mods |= TERM_KEY_MOD_ALT;
  if (state & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED))
    mods |= TERM_KEY_MOD_CTRL;
  return mods;
}

static term_color_t term_color_ref_to_rgba(COLORREF color) {
  return TERM_RGBA(GetRValue(color), GetGValue(color), GetBValue(color), 255);
}

static term_color_t term_ansi_index_to_rgba(uint8_t index) {
  static const term_color_t palette[16] = {
      TERM_RGBA(0, 0, 0, 255),
      TERM_RGBA(128, 0, 0, 255),
      TERM_RGBA(0, 128, 0, 255),
      TERM_RGBA(128, 128, 0, 255),
      TERM_RGBA(0, 0, 128, 255),
      TERM_RGBA(128, 0, 128, 255),
      TERM_RGBA(0, 128, 128, 255),
      TERM_RGBA(192, 192, 192, 255),
      TERM_RGBA(128, 128, 128, 255),
      TERM_RGBA(255, 0, 0, 255),
      TERM_RGBA(0, 255, 0, 255),
      TERM_RGBA(255, 255, 0, 255),
      TERM_RGBA(0, 0, 255, 255),
      TERM_RGBA(255, 0, 255, 255),
      TERM_RGBA(0, 255, 255, 255),
      TERM_RGBA(255, 255, 255, 255),
  };
  return palette[index & 0x0fu];
}

static void term_platform_load_defaults(void) {
  CONSOLE_SCREEN_BUFFER_INFO info;
  if (!GetConsoleScreenBufferInfo(gTerm.out, &info))
    return;

  uint8_t fgIndex = (uint8_t)(info.wAttributes & 0x0f);
  uint8_t bgIndex = (uint8_t)((info.wAttributes >> 4) & 0x0f);
  CONSOLE_SCREEN_BUFFER_INFOEX infoEx;
  memset(&infoEx, 0, sizeof(infoEx));
  infoEx.cbSize = sizeof(infoEx);

  if (GetConsoleScreenBufferInfoEx(gTerm.out, &infoEx)) {
    gTerm.defaultFg = term_color_ref_to_rgba(infoEx.ColorTable[fgIndex]);
    gTerm.defaultBg = term_color_ref_to_rgba(infoEx.ColorTable[bgIndex]);
  } else {
    gTerm.defaultFg = term_ansi_index_to_rgba(fgIndex);
    gTerm.defaultBg = term_ansi_index_to_rgba(bgIndex);
  }
}

static void term_platform_get_size(int* width, int* height) {
  CONSOLE_SCREEN_BUFFER_INFO info;
  if (GetConsoleScreenBufferInfo(gTerm.out, &info)) {
    *width = info.srWindow.Right - info.srWindow.Left + 1;
    *height = info.srWindow.Bottom - info.srWindow.Top + 1;
    return;
  }
  *width = gTerm.width > 0 ? gTerm.width : 80;
  *height = gTerm.height > 0 ? gTerm.height : 25;
}

static bool term_platform_init(void) {
  gTerm.in = GetStdHandle(STD_INPUT_HANDLE);
  gTerm.out = GetStdHandle(STD_OUTPUT_HANDLE);
  if (!gTerm.in || !gTerm.out || gTerm.in == INVALID_HANDLE_VALUE ||
      gTerm.out == INVALID_HANDLE_VALUE)
    return false;

  if (!GetConsoleMode(gTerm.in, &gTerm.oldInMode))
    return false;
  gTerm.hasOldInMode = true;
  if (!GetConsoleMode(gTerm.out, &gTerm.oldOutMode))
    return false;
  gTerm.hasOldOutMode = true;

  DWORD inMode = gTerm.oldInMode;
  inMode &= ~(DWORD)(ENABLE_ECHO_INPUT | ENABLE_LINE_INPUT | ENABLE_PROCESSED_INPUT |
                     ENABLE_QUICK_EDIT_MODE);
  inMode |= ENABLE_WINDOW_INPUT | ENABLE_EXTENDED_FLAGS;
  if (!SetConsoleMode(gTerm.in, inMode))
    return false;

  DWORD outMode = gTerm.oldOutMode;
  outMode |= ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING;
  if (!SetConsoleMode(gTerm.out, outMode))
    return false;

  term_platform_load_defaults();
  return true;
}

static void term_platform_quit(void) {
  if (gTerm.hasOldInMode && gTerm.in && gTerm.in != INVALID_HANDLE_VALUE)
    SetConsoleMode(gTerm.in, gTerm.oldInMode);
  if (gTerm.hasOldOutMode && gTerm.out && gTerm.out != INVALID_HANDLE_VALUE)
    SetConsoleMode(gTerm.out, gTerm.oldOutMode);
}

static bool term_platform_read_record(INPUT_RECORD* record, int timeoutMs) {
  DWORD waitTimeout = timeoutMs < 0 ? INFINITE : (DWORD)timeoutMs;
  if (WaitForSingleObject(gTerm.in, waitTimeout) != WAIT_OBJECT_0)
    return false;

  static term_readconsoleinputexw_fn readConsoleInputExW = NULL;
  static bool readConsoleInputExWLoaded = false;
  if (!readConsoleInputExWLoaded) {
    HMODULE kernel32 = GetModuleHandleA("kernel32.dll");
    if (kernel32) {
      FARPROC proc = GetProcAddress(kernel32, "ReadConsoleInputExW");
      memcpy(&readConsoleInputExW, &proc, sizeof(proc));
    }
    readConsoleInputExWLoaded = true;
  }

  DWORD count = 0;
  if (readConsoleInputExW)
    return readConsoleInputExW(gTerm.in, record, 1, &count, CONSOLE_READ_NOWAIT) &&
           count == 1;

  if (!PeekConsoleInputW(gTerm.in, record, 1, &count) || count == 0)
    return false;
  return ReadConsoleInputW(gTerm.in, record, 1, &count) && count == 1;
}

static int term_key_from_record(const KEY_EVENT_RECORD* key) {
  if (!key->bKeyDown)
    return TERM_KEY_NONE;

  int mods = term_mods_from_control_state(key->dwControlKeyState);
  uint32_t codepoint = (uint16_t)key->uChar.UnicodeChar;
  if (gTerm.pendingHighSurrogate &&
      (codepoint < 0xdc00u || codepoint > 0xdfffu))
    gTerm.pendingHighSurrogate = 0;

  switch (key->wVirtualKeyCode) {
    case VK_UP:
      return term_set_keymods(TERM_KEY_UP, mods);
    case VK_DOWN:
      return term_set_keymods(TERM_KEY_DOWN, mods);
    case VK_RIGHT:
      return term_set_keymods(TERM_KEY_RIGHT, mods);
    case VK_LEFT:
      return term_set_keymods(TERM_KEY_LEFT, mods);
    case VK_END:
      return term_set_keymods(TERM_KEY_END, mods);
    case VK_HOME:
      return term_set_keymods(TERM_KEY_HOME, mods);
    case VK_INSERT:
      return term_set_keymods(TERM_KEY_INSERT, mods);
    case VK_DELETE:
      return term_set_keymods(TERM_KEY_DELETE, mods);
    case VK_PRIOR:
      return term_set_keymods(TERM_KEY_PAGEUP, mods);
    case VK_NEXT:
      return term_set_keymods(TERM_KEY_PAGEDOWN, mods);
    case VK_F1:
      return term_set_keymods(TERM_KEY_F1, mods);
    case VK_F2:
      return term_set_keymods(TERM_KEY_F2, mods);
    case VK_F3:
      return term_set_keymods(TERM_KEY_F3, mods);
    case VK_F4:
      return term_set_keymods(TERM_KEY_F4, mods);
    case VK_F5:
      return term_set_keymods(TERM_KEY_F5, mods);
    case VK_F6:
      return term_set_keymods(TERM_KEY_F6, mods);
    case VK_F7:
      return term_set_keymods(TERM_KEY_F7, mods);
    case VK_F8:
      return term_set_keymods(TERM_KEY_F8, mods);
    case VK_F9:
      return term_set_keymods(TERM_KEY_F9, mods);
    case VK_F10:
      return term_set_keymods(TERM_KEY_F10, mods);
    case VK_F11:
      return term_set_keymods(TERM_KEY_F11, mods);
    case VK_F12:
      return term_set_keymods(TERM_KEY_F12, mods);
    case VK_RETURN:
      return term_set_keymods(TERM_KEY_ENTER, mods);
    case VK_BACK:
      return term_set_keymods(TERM_KEY_BACKSPACE, mods);
    case VK_TAB:
      return term_set_keymods(TERM_KEY_TAB, mods);
    case VK_ESCAPE:
      return term_set_keymods(TERM_KEY_ESCAPE, mods);
    default:
      break;
  }

  if (codepoint >= 0xd800u && codepoint <= 0xdbffu) {
    gTerm.pendingHighSurrogate = (wchar_t)codepoint;
    return TERM_KEY_NONE;
  }
  if (codepoint >= 0xdc00u && codepoint <= 0xdfffu && gTerm.pendingHighSurrogate) {
    uint32_t high = (uint16_t)gTerm.pendingHighSurrogate;
    gTerm.pendingHighSurrogate = 0;
    codepoint = 0x10000u + ((high - 0xd800u) << 10) + (codepoint - 0xdc00u);
  } else {
    gTerm.pendingHighSurrogate = 0;
  }

  if (codepoint == 0 && key->wVirtualKeyCode == VK_SPACE && (mods & TERM_KEY_MOD_CTRL))
    return term_set_keymods(' ', mods);
  if (codepoint == 0)
    return TERM_KEY_NONE;

  int ctrlBase = term_key_ctrl_base((int)codepoint);
  if (ctrlBase != TERM_KEY_NONE)
    return term_set_keymods(ctrlBase, mods | TERM_KEY_MOD_CTRL);
  return term_set_keymods((int)codepoint, mods);
}

static int term_platform_read_key(bool blocking) {
  for (;;) {
    INPUT_RECORD record;
    if (!term_platform_read_record(&record, blocking ? -1 : 0))
      return TERM_KEY_NONE;
    if (record.EventType == WINDOW_BUFFER_SIZE_EVENT) {
      gTermResizePending = 1;
      return TERM_KEY_NONE;
    }
    if (record.EventType != KEY_EVENT)
      continue;

    int key = term_key_from_record(&record.Event.KeyEvent);
    if (key != TERM_KEY_NONE)
      return key;
  }
}

#  else

static void term_handle_winch(int sig) {
  (void)sig;
  gTermResizePending = 1;
}

static void term_platform_get_size(int* width, int* height) {
  struct winsize ws;
  if (ioctl(gTerm.outFd, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
    *width = ws.ws_col;
    *height = ws.ws_row;
    return;
  }
  *width = gTerm.width > 0 ? gTerm.width : 80;
  *height = gTerm.height > 0 ? gTerm.height : 25;
}

static bool term_platform_init(void) {
  gTerm.inFd = STDIN_FILENO;
  gTerm.outFd = STDOUT_FILENO;
  if (!isatty(gTerm.inFd) || !isatty(gTerm.outFd))
    return false;

  if (tcgetattr(gTerm.inFd, &gTerm.oldTermios) != 0)
    return false;
  gTerm.hasOldTermios = true;

  gTerm.oldFlags = fcntl(gTerm.inFd, F_GETFL, 0);
  if (gTerm.oldFlags < 0)
    return false;
  gTerm.hasOldFlags = true;

  struct termios raw = gTerm.oldTermios;
  raw.c_iflag &= (tcflag_t) ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
  raw.c_oflag &= (tcflag_t)~OPOST;
  raw.c_cflag |= (tcflag_t)CS8;
  raw.c_lflag &= (tcflag_t) ~(ECHO | ICANON | IEXTEN | ISIG);
  raw.c_cc[VMIN] = 0;
  raw.c_cc[VTIME] = 0;
  if (tcsetattr(gTerm.inFd, TCSAFLUSH, &raw) != 0)
    return false;
  if (fcntl(gTerm.inFd, F_SETFL, gTerm.oldFlags | O_NONBLOCK) != 0)
    return false;

  gTerm.oldWinchHandler = signal(SIGWINCH, term_handle_winch);
  if (gTerm.oldWinchHandler == SIG_ERR)
    return false;
  gTerm.hasOldWinchHandler = true;
  return true;
}

static void term_platform_quit(void) {
  if (gTerm.hasOldTermios)
    tcsetattr(gTerm.inFd, TCSAFLUSH, &gTerm.oldTermios);
  if (gTerm.hasOldFlags)
    fcntl(gTerm.inFd, F_SETFL, gTerm.oldFlags);
  if (gTerm.hasOldWinchHandler)
    signal(SIGWINCH, gTerm.oldWinchHandler);
}

static bool term_fill_input_buffer(int timeoutMs) {
  if (gTerm.inBufferCount > 0)
    return true;

  for (;;) {
    struct pollfd pfd;
    pfd.fd = gTerm.inFd;
    pfd.events = POLLIN;
    pfd.revents = 0;

    int result = poll(&pfd, 1, timeoutMs);
    if (result == 0)
      return false;
    if (result < 0) {
      if (errno == EINTR) {
        if (gTermResizePending)
          return false;
        continue;
      }
      return false;
    }
    if ((pfd.revents & POLLIN) == 0)
      return false;

    ssize_t count = read(gTerm.inFd, gTerm.inBuffer, sizeof(gTerm.inBuffer));
    if (count > 0) {
      gTerm.inBufferStart = 0;
      gTerm.inBufferCount = (int)count;
      return true;
    }
    if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
      return false;
    if (count < 0 && errno == EINTR) {
      if (gTermResizePending)
        return false;
      continue;
    }
    return false;
  }
}

static bool term_read_input_byte(int timeoutMs, unsigned char* byte) {
  if (!byte || !term_fill_input_buffer(timeoutMs))
    return false;

  *byte = gTerm.inBuffer[gTerm.inBufferStart++];
  if (--gTerm.inBufferCount == 0)
    gTerm.inBufferStart = 0;
  return true;
}

static int term_decode_input_byte(unsigned char byte, bool blocking);

static int term_decode_utf8(unsigned char firstByte, bool blocking) {
  unsigned char bytes[4];
  int length;
  uint32_t codepoint;
  bytes[0] = firstByte;

  if ((firstByte & 0xe0u) == 0xc0u)
    length = 2;
  else if ((firstByte & 0xf0u) == 0xe0u)
    length = 3;
  else if ((firstByte & 0xf8u) == 0xf0u)
    length = 4;
  else
    return TERM_KEY_NONE;

  for (int i = 1; i < length; ++i) {
    if (!term_read_input_byte(blocking ? -1 : 0, &bytes[i]) ||
        (bytes[i] & 0xc0u) != 0x80u)
      return TERM_KEY_NONE;
  }

  if (length == 2)
    codepoint = ((uint32_t)(bytes[0] & 0x1fu) << 6) | (uint32_t)(bytes[1] & 0x3fu);
  else if (length == 3)
    codepoint = ((uint32_t)(bytes[0] & 0x0fu) << 12) |
                ((uint32_t)(bytes[1] & 0x3fu) << 6) | (uint32_t)(bytes[2] & 0x3fu);
  else
    codepoint = ((uint32_t)(bytes[0] & 0x07u) << 18) |
                ((uint32_t)(bytes[1] & 0x3fu) << 12) |
                ((uint32_t)(bytes[2] & 0x3fu) << 6) | (uint32_t)(bytes[3] & 0x3fu);

  if ((length == 2 && codepoint < 0x80u) || (length == 3 && codepoint < 0x800u) ||
      (length == 4 && codepoint < 0x10000u) ||
      (codepoint >= 0xd800u && codepoint <= 0xdfffu) || codepoint > 0x10ffffu)
    return TERM_KEY_NONE;
  return (int)codepoint;
}

static int term_key_ansi_mods(int value) {
  if (value < 2 || value > 8)
    return 0;
  value -= 1;
  return ((value & 1) ? TERM_KEY_MOD_SHIFT : 0) | ((value & 2) ? TERM_KEY_MOD_ALT : 0) |
         ((value & 4) ? TERM_KEY_MOD_CTRL : 0);
}

static int term_parse_ansi_params(const char* sequence, int length, int* params, int maxParams) {
  int count = 0;
  int value = 0;
  bool hasValue = false;

  for (int i = 0; i < length - 1; ++i) {
    char ch = sequence[i];
    if (ch >= '0' && ch <= '9') {
      value = value * 10 + (ch - '0');
      hasValue = true;
    } else if (ch == ';') {
      if (count < maxParams)
        params[count++] = hasValue ? value : 0;
      value = 0;
      hasValue = false;
    } else {
      return count;
    }
  }

  if ((hasValue || count > 0) && count < maxParams)
    params[count++] = hasValue ? value : 0;
  return count;
}

static int term_decode_csi_sequence(const char* sequence, int length) {
  int params[4] = {0};
  int paramCount = term_parse_ansi_params(sequence, length, params, 4);
  int mods = paramCount >= 2 ? term_key_ansi_mods(params[paramCount - 1]) : 0;

  switch (sequence[length - 1]) {
    case 'A':
      return term_set_keymods(TERM_KEY_UP, mods);
    case 'B':
      return term_set_keymods(TERM_KEY_DOWN, mods);
    case 'C':
      return term_set_keymods(TERM_KEY_RIGHT, mods);
    case 'D':
      return term_set_keymods(TERM_KEY_LEFT, mods);
    case 'F':
      return term_set_keymods(TERM_KEY_END, mods);
    case 'H':
      return term_set_keymods(TERM_KEY_HOME, mods);
    case 'P':
      return term_set_keymods(TERM_KEY_F1, mods);
    case 'Q':
      return term_set_keymods(TERM_KEY_F2, mods);
    case 'R':
      return term_set_keymods(TERM_KEY_F3, mods);
    case 'S':
      return term_set_keymods(TERM_KEY_F4, mods);
    case 'Z':
      return term_set_keymods(TERM_KEY_TAB, TERM_KEY_MOD_SHIFT | mods);
    case '~':
      break;
    default:
      return TERM_KEY_NONE;
  }

  if (paramCount == 0)
    return TERM_KEY_NONE;
  switch (params[0]) {
    case 1:
    case 7:
      return term_set_keymods(TERM_KEY_HOME, mods);
    case 2:
      return term_set_keymods(TERM_KEY_INSERT, mods);
    case 3:
      return term_set_keymods(TERM_KEY_DELETE, mods);
    case 4:
    case 8:
      return term_set_keymods(TERM_KEY_END, mods);
    case 5:
      return term_set_keymods(TERM_KEY_PAGEUP, mods);
    case 6:
      return term_set_keymods(TERM_KEY_PAGEDOWN, mods);
    case 11:
      return term_set_keymods(TERM_KEY_F1, mods);
    case 12:
      return term_set_keymods(TERM_KEY_F2, mods);
    case 13:
      return term_set_keymods(TERM_KEY_F3, mods);
    case 14:
      return term_set_keymods(TERM_KEY_F4, mods);
    case 15:
      return term_set_keymods(TERM_KEY_F5, mods);
    case 17:
      return term_set_keymods(TERM_KEY_F6, mods);
    case 18:
      return term_set_keymods(TERM_KEY_F7, mods);
    case 19:
      return term_set_keymods(TERM_KEY_F8, mods);
    case 20:
      return term_set_keymods(TERM_KEY_F9, mods);
    case 21:
      return term_set_keymods(TERM_KEY_F10, mods);
    case 23:
      return term_set_keymods(TERM_KEY_F11, mods);
    case 24:
      return term_set_keymods(TERM_KEY_F12, mods);
    default:
      return TERM_KEY_NONE;
  }
}

static int term_decode_ss3_sequence(const char* sequence, int length) {
  int params[4] = {0};
  int paramCount = term_parse_ansi_params(sequence, length, params, 4);
  int mods = paramCount >= 2 ? term_key_ansi_mods(params[paramCount - 1]) : 0;

  switch (sequence[length - 1]) {
    case 'A':
      return term_set_keymods(TERM_KEY_UP, mods);
    case 'B':
      return term_set_keymods(TERM_KEY_DOWN, mods);
    case 'C':
      return term_set_keymods(TERM_KEY_RIGHT, mods);
    case 'D':
      return term_set_keymods(TERM_KEY_LEFT, mods);
    case 'F':
      return term_set_keymods(TERM_KEY_END, mods);
    case 'H':
      return term_set_keymods(TERM_KEY_HOME, mods);
    case 'P':
      return term_set_keymods(TERM_KEY_F1, mods);
    case 'Q':
      return term_set_keymods(TERM_KEY_F2, mods);
    case 'R':
      return term_set_keymods(TERM_KEY_F3, mods);
    case 'S':
      return term_set_keymods(TERM_KEY_F4, mods);
    default:
      return TERM_KEY_NONE;
  }
}

static int term_read_escape_sequence(bool blocking) {
  unsigned char introducer;
  unsigned char next;
  char sequence[32];
  int timeoutMs = blocking ? 25 : 0;

  if (!term_read_input_byte(timeoutMs, &next))
    return term_set_keymods(TERM_KEY_ESCAPE, 0);
  if (next != '[' && next != 'O') {
    if (next == 0x1b)
      return term_set_keymods(TERM_KEY_ESCAPE, TERM_KEY_MOD_ALT);
    int key = term_decode_input_byte(next, blocking);
    return term_set_keymods(key, term_keymods() | TERM_KEY_MOD_ALT);
  }

  introducer = next;
  for (int i = 0; i < (int)sizeof(sequence) - 1; ++i) {
    if (!term_read_input_byte(timeoutMs, &next))
      return term_set_keymods(TERM_KEY_ESCAPE, 0);
    sequence[i] = (char)next;
    if (next >= 0x40u && next <= 0x7eu) {
      sequence[i + 1] = '\0';
      return introducer == '[' ? term_decode_csi_sequence(sequence, i + 1)
                               : term_decode_ss3_sequence(sequence, i + 1);
    }
  }
  return term_set_keymods(TERM_KEY_ESCAPE, 0);
}

static int term_decode_input_byte(unsigned char byte, bool blocking) {
  if (byte == 0x1b)
    return term_read_escape_sequence(blocking);
  if (byte == '\r' || byte == '\n')
    return term_set_keymods(TERM_KEY_ENTER, 0);
  if (byte == '\t')
    return term_set_keymods(TERM_KEY_TAB, 0);
  if (byte == 0x08 || byte == 0x7f)
    return term_set_keymods(TERM_KEY_BACKSPACE, 0);

  int ctrlBase = term_key_ctrl_base(byte);
  if (ctrlBase != TERM_KEY_NONE)
    return term_set_keymods(ctrlBase, TERM_KEY_MOD_CTRL);
  if (byte < 0x80)
    return term_set_keymods(byte, 0);
  return term_set_keymods(term_decode_utf8(byte, blocking), 0);
}

static int term_platform_read_key(bool blocking) {
  unsigned char byte;
  if (!term_read_input_byte(blocking ? -1 : 0, &byte))
    return TERM_KEY_NONE;
  return term_decode_input_byte(byte, blocking);
}

#  endif

// =========================================================================================
// SHARED IMPLEMENTATION
// =========================================================================================

static bool term_resize_buffs(void) {
  int width;
  int height;
  gTermResizePending = 0;
  term_platform_get_size(&width, &height);
  if (!term_alloc_buff(width, height))
    return false;

  fputs("\x1b[2J\x1b[H", stdout);
  fflush(stdout);
  return true;
}

TERM_API bool term_init(void) {
  if (gTerm.active)
    return true;

  memset(&gTerm, 0, sizeof(gTerm));
  gTerm.defaultFg = term_fallback_default_fg();
  gTerm.defaultBg = term_fallback_default_bg();
  if (!term_platform_init()) {
    term_platform_quit();
    memset(&gTerm, 0, sizeof(gTerm));
    return false;
  }

  int width;
  int height;
  term_platform_get_size(&width, &height);
  if (!term_alloc_buff(width, height)) {
    term_platform_quit();
    term_free_buffs();
    memset(&gTerm, 0, sizeof(gTerm));
    return false;
  }

  fputs("\x1b[?25l\x1b[2J\x1b[H", stdout);
  fflush(stdout);
  gTerm.active = true;
  return true;
}

TERM_API void term_quit(void) {
  if (gTerm.active) {
    fputs("\x1b[0m\x1b[?25h\x1b[2J\x1b[H", stdout);
    fflush(stdout);
  }

  term_platform_quit();
  term_free_buffs();
  memset(&gTerm, 0, sizeof(gTerm));
  gTermResizePending = 0;
}

TERM_API int term_width(void) {
  return gTerm.width;
}

TERM_API int term_height(void) {
  return gTerm.height;
}

TERM_API term_color_t term_default_fg(void) {
  return gTerm.defaultFg;
}

TERM_API term_color_t term_default_bg(void) {
  return gTerm.defaultBg;
}

TERM_API int term_keymods(void) {
  return gTerm.lastKeyMods;
}

TERM_API int term_poll(void) {
  if (gTermResizePending) {
    (void)term_resize_buffs();
    return TERM_KEY_RESIZE;
  }

  int key = term_platform_read_key(false);
  if (key == TERM_KEY_NONE && gTermResizePending) {
    (void)term_resize_buffs();
    return TERM_KEY_RESIZE;
  }
  return key;
}

TERM_API int term_wait(void) {
  for (;;) {
    if (gTermResizePending) {
      (void)term_resize_buffs();
      return TERM_KEY_RESIZE;
    }

    int key = term_platform_read_key(true);
    if (key != TERM_KEY_NONE)
      return key;
  }
}

TERM_API void term_clear(void) {
  size_t count = (size_t)gTerm.width * (size_t)gTerm.height;
  for (size_t i = 0; i < count; ++i) {
    gTerm.cells[i].ch = L' ';
    gTerm.cells[i].fg = gTerm.defaultFg;
    gTerm.cells[i].bg = gTerm.defaultBg;
  }
}

TERM_API void term_put(int x, int y, wchar_t ch, term_color_t fg, term_color_t bg) {
  if (x < 0 || y < 0 || x >= gTerm.width || y >= gTerm.height)
    return;

  size_t index = (size_t)y * (size_t)gTerm.width + (size_t)x;
  gTerm.cells[index].ch = ch;
  gTerm.cells[index].fg = fg;
  gTerm.cells[index].bg = bg;
}

TERM_API void term_write(int x, int y, const wchar_t* text, term_color_t fg, term_color_t bg) {
  if (!text || y < 0 || y >= gTerm.height)
    return;

  while (*text && x < 0) {
    ++x;
    ++text;
  }
  while (*text && x < gTerm.width)
    term_put(x++, y, *text++, fg, bg);
}

TERM_API void term_render(void) {
  gTerm.outBufferCount = 0;
  term_color_t currentFg = gTerm.defaultFg;
  term_color_t currentBg = gTerm.defaultBg;
  bool haveCurrentColors = false;

  for (int y = 0; y < gTerm.height; ++y) {
    for (int x = 0; x < gTerm.width; ++x) {
      size_t index = (size_t)y * (size_t)gTerm.width + (size_t)x;
      term_cell_t* cell = &gTerm.cells[index];
      term_cell_t* old = &gTerm.oldCells[index];
      if (cell->ch == old->ch && cell->fg == old->fg && cell->bg == old->bg)
        continue;

      term_appendf("\x1b[%d;%dH", y + 1, x + 1);
      if (!haveCurrentColors || cell->fg != currentFg) {
        term_append_color_fg(cell->fg);
        currentFg = cell->fg;
      }
      if (!haveCurrentColors || cell->bg != currentBg) {
        term_append_color_bg(cell->bg);
        currentBg = cell->bg;
      }

      haveCurrentColors = true;
      term_append_utf8(cell->ch);
      *old = *cell;
    }
  }

  term_append("\x1b[0m");
  if (gTerm.outBufferCount > 0) {
    fwrite(gTerm.outBuffer, 1, gTerm.outBufferCount, stdout);
    fflush(stdout);
  }
}

#endif

// =========================================================================================
// END OF FILE
// =========================================================================================

#ifdef __cplusplus
}
#endif

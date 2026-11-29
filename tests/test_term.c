/* The drawing tests install a small in-memory screen so they can run without
 * putting the developer's terminal into raw mode. Real console setup still
 * needs a separate interactive or pseudo-terminal integration test. */
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#  define _DARWIN_C_SOURCE 1
#endif
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#  define _POSIX_C_SOURCE 200809L
#endif

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#  include <fcntl.h>
#  include <io.h>
#  define test_dup _dup
#  define test_dup2 _dup2
#  define test_close _close
#  define test_fileno _fileno
#else
#  include <unistd.h>
#  define test_dup dup
#  define test_dup2 dup2
#  define test_close close
#  define test_fileno fileno
#endif

static int allocation_calls;
static int fail_allocation = -1;
static int live_allocations;

static int should_fail_allocation(void) {
  return allocation_calls++ == fail_allocation;
}

static void* test_malloc(size_t size) {
  if (should_fail_allocation())
    return NULL;
  void* ptr = malloc(size);
  if (ptr)
    ++live_allocations;
  return ptr;
}

static void* test_calloc(size_t count, size_t size) {
  if (should_fail_allocation())
    return NULL;
  void* ptr = calloc(count, size);
  if (ptr)
    ++live_allocations;
  return ptr;
}

static void test_free(void* ptr) {
  if (ptr)
    --live_allocations;
  free(ptr);
}

#define TERM_MALLOC(size) test_malloc(size)
#define TERM_CALLOC(count, size) test_calloc((count), (size))
#define TERM_FREE(ptr) test_free(ptr)
#define TERM_IMPLEMENTATION
#include "term.h"

static FILE* open_capture(void) {
#ifdef _WIN32
  wchar_t directory[MAX_PATH];
  wchar_t filename[MAX_PATH];
  DWORD length = GetTempPathW(MAX_PATH, directory);
  if (length == 0 || length >= MAX_PATH ||
      !GetTempFileNameW(directory, L"nli", 0, filename))
    return NULL;

  HANDLE handle = CreateFileW(filename, GENERIC_READ | GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING,
                              FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
  if (handle == INVALID_HANDLE_VALUE) {
    DeleteFileW(filename);
    return NULL;
  }
  int fd = _open_osfhandle((intptr_t)handle, _O_RDWR | _O_BINARY);
  if (fd < 0) {
    CloseHandle(handle);
    return NULL;
  }
  FILE* capture = _fdopen(fd, "w+b");
  if (!capture)
    _close(fd);
  return capture;
#else
  return tmpfile();
#endif
}

static int failures;
static int tests_run;

#define CHECK(expr)                                                                  \
  do {                                                                               \
    if (!(expr)) {                                                                   \
      fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #expr);     \
      ++failures;                                                                    \
      return;                                                                        \
    }                                                                                \
  } while (0)

#define RUN(test)          \
  do {                     \
    ++tests_run;           \
    test();                \
  } while (0)

static const term_color_t default_fg = TERM_RGBA(255, 255, 255, 255);
static const term_color_t default_bg = TERM_RGBA(0, 0, 0, 255);
static const term_color_t test_fg = TERM_RGBA(1, 2, 3, 255);
static const term_color_t test_bg = TERM_RGBA(4, 5, 6, 255);

static void setup_screen(int width, int height) {
  term_quit();
  fail_allocation = -1;
  allocation_calls = 0;
  gTerm.defaultFg = default_fg;
  gTerm.defaultBg = default_bg;
  if (!term_alloc_buff(width, height)) {
    fprintf(stderr, "could not allocate test screen\n");
    exit(1);
  }
}

static void test_color_packing(void) {
  CHECK(TERM_RGBA(0x12, 0x34, 0x56, 0x78) == UINT32_C(0x12345678));
  CHECK(TERM_RGBA(0x101, 0x202, 0x303, 0x404) == UINT32_C(0x01020304));
  CHECK((TERM_KEY_MOD_SHIFT & TERM_KEY_MOD_ALT) == 0);
  CHECK((TERM_KEY_MOD_MASK & TERM_KEY_UP) == 0);
}

/* stdout is redirected to a temporary file by main, so initialization must
 * reject it rather than changing console state. */
static void test_init_rejects_nonterminal_output(void) {
  term_quit();
#ifdef _WIN32
  HANDLE old_output = GetStdHandle(STD_OUTPUT_HANDLE);
  intptr_t redirected_output = _get_osfhandle(test_fileno(stdout));
  CHECK(redirected_output != -1);
  CHECK(SetStdHandle(STD_OUTPUT_HANDLE, (HANDLE)redirected_output));
#endif
  bool initialized = term_init();
  if (initialized)
    term_quit();
#ifdef _WIN32
  BOOL restored = SetStdHandle(STD_OUTPUT_HANDLE, old_output);
  CHECK(restored);
#endif
  CHECK(!initialized);
  CHECK(term_width() == 0);
  CHECK(term_height() == 0);
  CHECK(live_allocations == 0);
  term_quit();
}

static void test_drawing_and_clipping(void) {
  setup_screen(4, 2);
  CHECK(term_width() == 4);
  CHECK(term_height() == 2);
  CHECK(term_default_fg() == default_fg);
  CHECK(term_default_bg() == default_bg);

  term_put(1, 0, L'X', test_fg, test_bg);
  term_put(-1, 0, L'?', test_fg, test_bg);
  term_put(4, 0, L'?', test_fg, test_bg);
  term_put(0, -1, L'?', test_fg, test_bg);
  term_put(0, 2, L'?', test_fg, test_bg);
  term_write(-2, 1, L"abcde", test_fg, test_bg);
  term_write(3, 0, L"yz", test_fg, test_bg);
  term_write(0, -1, L"ignored", test_fg, test_bg);
  term_write(0, 2, L"ignored", test_fg, test_bg);
  term_write(0, 0, NULL, test_fg, test_bg);

  CHECK(gTerm.cells[0].ch == L' ');
  CHECK(gTerm.cells[1].ch == L'X');
  CHECK(gTerm.cells[1].fg == test_fg);
  CHECK(gTerm.cells[1].bg == test_bg);
  CHECK(gTerm.cells[2].ch == L' ');
  CHECK(gTerm.cells[3].ch == L'y');
  CHECK(gTerm.cells[4].ch == L'c');
  CHECK(gTerm.cells[5].ch == L'd');
  CHECK(gTerm.cells[6].ch == L'e');
  CHECK(gTerm.cells[7].ch == L' ');

  term_clear();
  for (int i = 0; i < 8; ++i) {
    CHECK(gTerm.cells[i].ch == L' ');
    CHECK(gTerm.cells[i].fg == default_fg);
    CHECK(gTerm.cells[i].bg == default_bg);
  }
  term_quit();
  CHECK(live_allocations == 0);
}

static void test_screen_allocation_failures(void) {
  setup_screen(3, 2);
  term_put(2, 1, L'X', test_fg, test_bg);
  term_cell_t* previous_cells = gTerm.cells;

  CHECK(!term_alloc_buff(0, 2));
  CHECK(!term_alloc_buff(2, -1));
  CHECK(!term_alloc_buff(INT_MAX, INT_MAX));
  CHECK(gTerm.cells == previous_cells);
  CHECK(term_width() == 3 && term_height() == 2);

  for (int i = 0; i < 3; ++i) {
    allocation_calls = 0;
    fail_allocation = i;
    CHECK(!term_alloc_buff(4, 4));
    CHECK(gTerm.cells == previous_cells);
    CHECK(term_width() == 3 && term_height() == 2);
    CHECK(gTerm.cells[5].ch == L'X');
    CHECK(live_allocations == 3);
  }
  fail_allocation = -1;
  term_quit();
  CHECK(live_allocations == 0);
}

static void test_render(void) {
  static const char first[] = "\x1b[1;1H\x1b[38;2;1;2;3m\x1b[48;2;4;5;6mA"
                              "\x1b[1;2H\xce\xa9\x1b[0m";
  static const char second[] = "\x1b[0m";
  static const char changed[] = "\x1b[1;2H\x1b[39m\x1b[49m \x1b[0m";

  setup_screen(2, 1);
  term_put(0, 0, L'A', test_fg, test_bg);
  term_put(1, 0, L'\u03a9', test_fg, test_bg);
  term_render();
  CHECK(gTerm.outBufferCount == sizeof(first) - 1);
  CHECK(memcmp(gTerm.outBuffer, first, sizeof(first) - 1) == 0);

  term_render();
  CHECK(gTerm.outBufferCount == sizeof(second) - 1);
  CHECK(memcmp(gTerm.outBuffer, second, sizeof(second) - 1) == 0);

  term_put(1, 0, L' ', default_fg, default_bg);
  term_render();
  CHECK(gTerm.outBufferCount == sizeof(changed) - 1);
  CHECK(memcmp(gTerm.outBuffer, changed, sizeof(changed) - 1) == 0);
  term_quit();
  CHECK(live_allocations == 0);
}

#ifdef _WIN32
static void test_input_decoding(void) {
  KEY_EVENT_RECORD record;
  memset(&record, 0, sizeof(record));
  record.bKeyDown = TRUE;
  record.wVirtualKeyCode = VK_UP;
  record.dwControlKeyState = LEFT_CTRL_PRESSED | SHIFT_PRESSED;
  CHECK(term_key_from_record(&record) == TERM_KEY_UP);
  CHECK(term_keymods() == (TERM_KEY_MOD_CTRL | TERM_KEY_MOD_SHIFT));

  record.wVirtualKeyCode = 0;
  record.dwControlKeyState = 0;
  record.uChar.UnicodeChar = 3;
  CHECK(term_key_from_record(&record) == 'c');
  CHECK(term_keymods() == TERM_KEY_MOD_CTRL);

  record.uChar.UnicodeChar = (wchar_t)0xd83d;
  CHECK(term_key_from_record(&record) == TERM_KEY_NONE);
  record.uChar.UnicodeChar = (wchar_t)0xde00;
  CHECK(term_key_from_record(&record) == 0x1f600);
  CHECK(term_keymods() == 0);

  record.bKeyDown = FALSE;
  CHECK(term_key_from_record(&record) == TERM_KEY_NONE);
  term_quit();
}
#else
static void feed_input(const char* bytes, size_t size) {
  if (size > sizeof(gTerm.inBuffer)) {
    fprintf(stderr, "input fixture is too large\n");
    exit(1);
  }
  memcpy(gTerm.inBuffer, bytes, size);
  gTerm.inBufferStart = 0;
  gTerm.inBufferCount = (int)size;
}

#  define FEED(bytes) feed_input((bytes), sizeof(bytes) - 1)

static void test_input_decoding(void) {
  term_quit();
  FEED("\x1b[1;5A");
  CHECK(term_poll() == TERM_KEY_UP);
  CHECK(term_keymods() == TERM_KEY_MOD_CTRL);

  FEED("\x1b[Z");
  CHECK(term_poll() == TERM_KEY_TAB);
  CHECK(term_keymods() == TERM_KEY_MOD_SHIFT);

  FEED("\x1b" "x");
  CHECK(term_poll() == 'x');
  CHECK(term_keymods() == TERM_KEY_MOD_ALT);

  FEED("\x03");
  CHECK(term_poll() == 'c');
  CHECK(term_keymods() == TERM_KEY_MOD_CTRL);

  FEED("\xf0\x9f\x98\x80");
  CHECK(term_poll() == 0x1f600);
  CHECK(term_keymods() == 0);

  FEED("\xc0\x80");
  CHECK(term_poll() == TERM_KEY_NONE);
  CHECK(term_keymods() == 0);
  term_quit();
}
#endif

int main(void) {
  static const char expected_output[] =
      "\x1b[1;1H\x1b[38;2;1;2;3m\x1b[48;2;4;5;6mA"
      "\x1b[1;2H\xce\xa9\x1b[0m"
      "\x1b[0m"
      "\x1b[1;2H\x1b[39m\x1b[49m \x1b[0m";
  char output[sizeof(expected_output)];
  FILE* capture = open_capture();
  if (!capture) {
    perror("tmpfile");
    return 1;
  }

  fflush(stdout);
  int saved_stdout = test_dup(test_fileno(stdout));
  if (saved_stdout < 0 || test_dup2(test_fileno(capture), test_fileno(stdout)) < 0) {
    perror("redirect stdout");
    if (saved_stdout >= 0)
      test_close(saved_stdout);
    fclose(capture);
    return 1;
  }

  RUN(test_color_packing);
  RUN(test_init_rejects_nonterminal_output);
  RUN(test_drawing_and_clipping);
  RUN(test_screen_allocation_failures);
  RUN(test_render);
  RUN(test_input_decoding);

  fflush(stdout);
  if (test_dup2(saved_stdout, test_fileno(stdout)) < 0) {
    perror("restore stdout");
    ++failures;
  }
  test_close(saved_stdout);
  if (fseek(capture, 0, SEEK_SET) != 0 ||
      fread(output, 1, sizeof(output), capture) != sizeof(expected_output) - 1 ||
      memcmp(output, expected_output, sizeof(expected_output) - 1) != 0) {
    fprintf(stderr, "render output did not match expected terminal sequences\n");
    ++failures;
  }
  fclose(capture);

  if (failures) {
    fprintf(stderr, "%d term test failure(s) in %d cases\n", failures, tests_run);
    return 1;
  }
  printf("term: %d tests passed\n", tests_run);
  return 0;
}

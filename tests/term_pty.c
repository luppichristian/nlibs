/* Exercise the real POSIX terminal backend without an interactive terminal. */
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#  define _DARWIN_C_SOURCE 1
#endif
#if !defined(_WIN32)
#  ifndef _XOPEN_SOURCE
#    define _XOPEN_SOURCE 700
#  endif

#  include <errno.h>
#  include <fcntl.h>
#  include <poll.h>
#  include <stdio.h>
#  include <stdlib.h>
#  include <string.h>
#  include <sys/ioctl.h>
#  include <termios.h>
#  include <unistd.h>

#  define TERM_IMPLEMENTATION
#  include "term.h"

#  define REQUIRE(expr)                                                               \
    do {                                                                              \
      if (!(expr)) {                                                                  \
        fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #expr);    \
        failed = 1;                                                                   \
        goto cleanup;                                                                 \
      }                                                                               \
    } while (0)

static int same_termios(const struct termios* a, const struct termios* b) {
  return a->c_iflag == b->c_iflag && a->c_oflag == b->c_oflag &&
         a->c_cflag == b->c_cflag && a->c_lflag == b->c_lflag &&
         memcmp(a->c_cc, b->c_cc, sizeof(a->c_cc)) == 0 &&
         cfgetispeed(a) == cfgetispeed(b) && cfgetospeed(a) == cfgetospeed(b);
}

int main(void) {
  int failed = 0;
  int initialized = 0;
  int saved_stdin = -1;
  int saved_stdout = -1;
  int master = -1;
  int slave = -1;
  struct termios before;
  struct termios raw;
  struct termios after;
  struct winsize size;
  int flags_before;
  char output[8192];
  size_t output_size = 0;

  master = posix_openpt(O_RDWR | O_NOCTTY);
  if (master < 0 || grantpt(master) != 0 || unlockpt(master) != 0) {
    fprintf(stderr, "SKIP: no usable POSIX pseudo-terminal: %s\n", strerror(errno));
    if (master >= 0)
      close(master);
    return 0;
  }

  char* slave_name = ptsname(master);
  if (!slave_name || (slave = open(slave_name, O_RDWR | O_NOCTTY)) < 0) {
    fprintf(stderr, "SKIP: cannot open pseudo-terminal slave: %s\n", strerror(errno));
    close(master);
    return 0;
  }

  memset(&size, 0, sizeof(size));
  size.ws_col = 12;
  size.ws_row = 4;
  if (ioctl(slave, TIOCSWINSZ, &size) != 0) {
    fprintf(stderr, "SKIP: pseudo-terminal sizing unavailable: %s\n", strerror(errno));
    close(slave);
    close(master);
    return 0;
  }

  REQUIRE(tcgetattr(slave, &before) == 0);
  flags_before = fcntl(slave, F_GETFL, 0);
  REQUIRE(flags_before >= 0);
  REQUIRE(fflush(stdout) == 0);
  saved_stdin = dup(STDIN_FILENO);
  saved_stdout = dup(STDOUT_FILENO);
  REQUIRE(saved_stdin >= 0 && saved_stdout >= 0);
  REQUIRE(dup2(slave, STDIN_FILENO) >= 0);
  REQUIRE(dup2(slave, STDOUT_FILENO) >= 0);

  REQUIRE(term_init());
  initialized = 1;
  REQUIRE(term_init()); /* repeated initialization is harmless */
  REQUIRE(term_width() == 12 && term_height() == 4);
  REQUIRE(tcgetattr(slave, &raw) == 0);
  REQUIRE((raw.c_lflag & (ECHO | ICANON)) == 0);
  REQUIRE((fcntl(slave, F_GETFL, 0) & O_NONBLOCK) != 0);

  term_put(1, 1, L'Z', term_default_fg(), term_default_bg());
  term_render();
  static const char key[] = "\x1b[1;5A";
  REQUIRE(write(master, key, sizeof(key) - 1) == (ssize_t)(sizeof(key) - 1));
  struct pollfd ready = {STDIN_FILENO, POLLIN, 0};
  REQUIRE(poll(&ready, 1, 1000) == 1 && (ready.revents & POLLIN));
  REQUIRE(term_poll() == TERM_KEY_UP);
  REQUIRE(term_keymods() == TERM_KEY_MOD_CTRL);

  term_quit();
  initialized = 0;
  REQUIRE(tcgetattr(slave, &after) == 0);
  REQUIRE(same_termios(&before, &after));
  REQUIRE(fcntl(slave, F_GETFL, 0) == flags_before);

  int master_flags = fcntl(master, F_GETFL, 0);
  REQUIRE(master_flags >= 0);
  REQUIRE(fcntl(master, F_SETFL, master_flags | O_NONBLOCK) == 0);
  for (;;) {
    ssize_t count = read(master, output + output_size, sizeof(output) - 1 - output_size);
    if (count > 0) {
      output_size += (size_t)count;
      REQUIRE(output_size < sizeof(output) - 1);
    } else {
      REQUIRE(count == 0 || errno == EAGAIN || errno == EWOULDBLOCK);
      break;
    }
  }
  output[output_size] = '\0';
  REQUIRE(strstr(output, "\x1b[?25l\x1b[2J\x1b[H") != NULL);
  REQUIRE(strstr(output, "\x1b[2;2HZ") != NULL);
  REQUIRE(strstr(output, "\x1b[0m\x1b[?25h\x1b[2J\x1b[H") != NULL);

cleanup:
  if (initialized)
    term_quit();
  if (saved_stdin >= 0) {
    if (dup2(saved_stdin, STDIN_FILENO) < 0)
      failed = 1;
    close(saved_stdin);
  }
  if (saved_stdout >= 0) {
    if (dup2(saved_stdout, STDOUT_FILENO) < 0)
      failed = 1;
    close(saved_stdout);
  }
  if (slave >= 0)
    close(slave);
  if (master >= 0)
    close(master);
  if (!failed)
    puts("term: pseudo-terminal integration passed");
  return failed ? 1 : 0;
}
#else
#  include <stdio.h>
int main(void) {
  fputs("SKIP: POSIX pseudo-terminals are unavailable on Windows\n", stderr);
  return 0;
}
#endif

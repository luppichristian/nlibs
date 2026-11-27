#define TERM_IMPLEMENTATION
#include "../term.h"

int main(void) {
  // Initialize the terminal backend before using any rendering or input APIs.
  if (!term_init())
    return 1;

  // Track the position of the highlighted cell.
  int x = 10;
  int y = 5;
  bool running = true;

  while (running) {
    // Redraw the full frame into the back buffer each iteration.
    term_clear();
    term_color_t defaultFg = term_default_fg();
    term_color_t defaultBg = term_default_bg();
    term_write(0, 0, L"Diff-rendered terminal UI", TERM_RGBA(120, 220, 120, 255), defaultBg);
    term_write(0, 1, L"Arrow keys move. Q or Escape quits.", defaultFg, defaultBg);
    // Draw a colored block by using a space character with a red background.
    term_put(x, y, L' ', TERM_RGBA(255, 255, 255, 255), TERM_RGBA(255, 0, 0, 255));
    term_render();

    // Wait for input, then update the block position or exit.
    int key = term_wait();
    switch (key) {
      case TERM_KEY_ESCAPE:
        running = false;
        break;

      case TERM_KEY_LEFT:
        x--;
        break;

      case TERM_KEY_RIGHT:
        x++;
        break;

      case TERM_KEY_UP:
        y--;
        break;

      case TERM_KEY_DOWN:
        y++;
        break;

      default:
        if (key == 'q' || key == 'Q')
          running = false;
        break;
    }
  }

  // Restore the console before exiting.
  term_quit();
  return 0;
}

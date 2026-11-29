#include "arena.h"
#include "term.h"

#include <string.h>

int main(void) {
  arena_t* arena = arena_create_fixed(128);
  char* text;
  if (!arena) return 1;
  text = arena_strdup(arena, "linked");
  if (!text || strcmp(text, "linked") != 0 || term_width() != 0) {
    arena_destroy(arena);
    return 1;
  }
  arena_destroy(arena);
  return 0;
}

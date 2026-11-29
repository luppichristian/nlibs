#define ARENA_IMPLEMENTATION
#include "arena.h"
#define TERM_IMPLEMENTATION
#include "term.h"

#include <cstring>

int main() {
  arena_t* parent = arena_create_dynamic(4096);
  if (!parent) return 1;

  arena_desc_t desc = {};
  desc.size = 128;
  arena_t* child = arena_create_child(parent, &desc);
  if (!child) {
    arena_destroy(parent);
    return 1;
  }

  const char* text = arena_strdup(child, "C++");
  const bool ok = text && std::strcmp(text, "C++") == 0 && term_width() == 0;
  arena_destroy(child);
  arena_destroy(parent);
  return ok ? 0 : 1;
}

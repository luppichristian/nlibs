#define ARENA_IMPLEMENTATION
#include "../arena.h"

#include <stdio.h>

int main(void) {
  // A dynamic arena grows as needed.
  arena_t* arena = arena_create_dynamic(4096);
  if (!arena) {
    fprintf(stderr, "Could not create arena\n");
    return 1;
  }

  // These allocations stay valid until the arena is cleared or destroyed.
  char* name = arena_strdup(arena, "Ada");
  int* scores = arena_calloc(arena, 3, sizeof(*scores));
  if (!name || !scores) {
    fprintf(stderr, "Could not allocate memory\n");
    arena_destroy(arena);
    return 1;
  }
  scores[0] = 90;
  scores[1] = 85;
  scores[2] = 95;
  printf("%s's scores: %d, %d, %d\n", name, scores[0], scores[1], scores[2]);

  // A scope releases temporary allocations together.
  if (!arena_scope_begin(arena)) {
    fprintf(stderr, "Could not begin scope\n");
    arena_destroy(arena);
    return 1;
  }
  char* message = arena_strdup(arena, "Temporary message");
  if (!message) {
    fprintf(stderr, "Could not allocate message\n");
    arena_destroy(arena);
    return 1;
  }
  printf("%s\n", message);
  arena_scope_end(arena);

  // Earlier allocations are still valid after the scope ends.
  printf("%s's average: %d\n", name, (scores[0] + scores[1] + scores[2]) / 3);
  printf("Arena memory in use: %zu bytes\n", arena_get_occupied_size(arena));

  // Destroying the arena releases all remaining allocations at once.
  arena_destroy(arena);
  return 0;
}

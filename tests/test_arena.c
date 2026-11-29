#define ARENA_IMPLEMENTATION
#include "arena.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__,       \
              #condition);                                                     \
      return false;                                                            \
    }                                                                          \
  } while (0)

static bool allocation_and_copies(void) {
  arena_t* arena = arena_create_dynamic(256);
  unsigned char source[] = {1, 2, 3, 4};
  unsigned char* copy;
  unsigned char* zero;
  char* string;
  void* aligned;
  size_t i;

  CHECK(arena != NULL);
  CHECK(arena_is_empty(arena));
  aligned = arena_alloc_aligned(arena, 13, 64);
  CHECK(aligned != NULL && (uintptr_t)aligned % 64 == 0);
  zero = (unsigned char*)arena_calloc(arena, 5, 3);
  CHECK(zero != NULL);
  for (i = 0; i < 15; ++i) CHECK(zero[i] == 0);
  copy = (unsigned char*)arena_memdup(arena, source, sizeof(source), 1);
  string = arena_strdup(arena, "arena copy");
  CHECK(copy != NULL && string != NULL);
  source[0] = 9;
  CHECK(memcmp(copy, "\1\2\3\4", 4) == 0);
  CHECK(strcmp(string, "arena copy") == 0);
  CHECK(arena_block_contains(arena_first_block(arena), aligned));
  CHECK(arena_get_occupied_size(arena) > 0);
  arena_destroy(arena);
  return true;
}

typedef struct {
  arena_event_t last;
  unsigned count;
} event_log_t;

static void record_event(const arena_event_t* event, void* user_data) {
  event_log_t* log = (event_log_t*)user_data;
  log->last = *event;
  ++log->count;
}

static bool failures_and_events(void) {
  arena_desc_t desc = {0};
  event_log_t log = {0};
  arena_t* arena;

  arena_set_event_callback(record_event, &log);
  desc.alignment = 3;
  CHECK(arena_create_ex(&desc) == NULL);
  CHECK(log.last.type == ARENA_EVENT_CREATE);
  CHECK(log.last.error == ARENA_ERROR_INVALID_ARGUMENT);
  arena = arena_create_fixed(64);
  CHECK(arena != NULL);
  CHECK(arena_alloc(arena, 0) == NULL);
  CHECK(log.last.type == ARENA_EVENT_ALLOC);
  CHECK(log.last.error == ARENA_ERROR_INVALID_ARGUMENT);
  CHECK(log.last.site.lc > 0 && log.last.site.srcfile != NULL);
  CHECK(arena_alloc_aligned(arena, 4, 3) == NULL);
  CHECK(log.last.error == ARENA_ERROR_INVALID_ARGUMENT);
  CHECK(arena_calloc(arena, SIZE_MAX, 2) == NULL);
  CHECK(log.last.error == ARENA_ERROR_OVERFLOW);
  CHECK(arena_alloc(arena, 1024) == NULL);
  CHECK(log.last.error == ARENA_ERROR_LIMIT);
  CHECK(arena_strdup(arena, NULL) == NULL);
  CHECK(log.last.error == ARENA_ERROR_INVALID_ARGUMENT);
  arena_destroy(arena);
  CHECK(log.last.type == ARENA_EVENT_DESTROY);
  CHECK(log.count > 0);
  arena_set_event_callback(NULL, NULL);
  return true;
}

static bool scopes_growth_and_clear(void) {
  arena_t* arena = arena_create_dynamic(256);
  char* permanent;
  size_t before;

  CHECK(arena != NULL);
  permanent = arena_strdup(arena, "permanent");
  CHECK(permanent != NULL);
  before = arena_get_occupied_size(arena);
  CHECK(arena_scope_begin(arena));
  CHECK(arena_scope_depth(arena) == 1);
  CHECK(arena_alloc(arena, 1024) != NULL);
  CHECK(arena_block_count(arena) > 1);
  CHECK(arena_scope_begin(arena));
  CHECK(arena_scope_depth(arena) == 2);
  CHECK(arena_alloc(arena, 4096) != NULL);
  arena_scope_end(arena);
  CHECK(arena_scope_depth(arena) == 1);
  arena_scope_end(arena);
  CHECK(arena_scope_depth(arena) == 0);
  CHECK(arena_block_count(arena) == 1);
  CHECK(arena_get_occupied_size(arena) == before);
  CHECK(strcmp(permanent, "permanent") == 0);
  CHECK(arena_alloc(arena, 2048) != NULL);
  CHECK(arena_block_count(arena) > 1);
  arena_clear(arena);
  CHECK(arena_block_count(arena) == 1);
  CHECK(arena_is_empty(arena));
  arena_destroy(arena);
  return true;
}

static bool retained_blocks(void) {
  arena_desc_t desc = {0};
  arena_t* arena;
  size_t blocks;

  desc.min_block_size = 128;
  desc.flags = ARENA_FLAG_KEEP_BLOCKS_CLEAR | ARENA_FLAG_KEEP_BLOCKS_SCOPE;
  arena = arena_create_ex(&desc);
  CHECK(arena != NULL);
  CHECK(arena_scope_begin(arena));
  CHECK(arena_alloc(arena, 1024) != NULL);
  blocks = arena_block_count(arena);
  CHECK(blocks > 1);
  arena_scope_end(arena);
  CHECK(arena_block_count(arena) == blocks);
  CHECK(arena_is_empty(arena));
  CHECK(arena_alloc(arena, 1024) != NULL);
  CHECK(arena_block_count(arena) == blocks);
  arena_clear(arena);
  CHECK(arena_block_count(arena) == blocks);
  CHECK(arena_is_empty(arena));
  arena_release_blocks(arena);
  CHECK(arena_block_count(arena) == 0);
  CHECK(arena_alloc(arena, 8) != NULL);
  arena_destroy(arena);
  return true;
}

static bool realloc_preserves_contents(void) {
  arena_desc_t desc = {0};
  arena_t* arena;
  unsigned char* first;
  unsigned char* grown;
  unsigned char* moved;
  size_t i;

  desc.min_block_size = 512;
  desc.flags = ARENA_FLAG_ZERO;
  arena = arena_create_ex(&desc);
  CHECK(arena != NULL);
  first = (unsigned char*)arena_alloc(arena, 16);
  CHECK(first != NULL);
  memset(first, 0x5a, 16);
  grown = (unsigned char*)arena_realloc(arena, first, 16, 32);
  CHECK(grown == first);
  for (i = 0; i < 16; ++i) CHECK(grown[i] == 0x5a);
  for (i = 16; i < 32; ++i) CHECK(grown[i] == 0);
  CHECK(arena_alloc(arena, 16) != NULL);
  moved = (unsigned char*)arena_realloc(arena, grown, 32, 2048);
  CHECK(moved != NULL && moved != grown);
  for (i = 0; i < 16; ++i) CHECK(moved[i] == 0x5a);
  for (i = 16; i < 2048; ++i) CHECK(moved[i] == 0);
  arena_destroy(arena);
  return true;
}

static bool supplied_buffers_and_blocks(void) {
  unsigned char buffer[2048];
  unsigned char extra[256];
  arena_t* arena;
  arena_block_t* block;
  void* allocation;

  CHECK(arena_create_from_buffer(NULL, 0) == NULL);
  CHECK(arena_create_from_buffer(buffer, 1) == NULL);
  arena = arena_create_from_buffer(buffer, sizeof(buffer));
  CHECK(arena != NULL && arena_get_type(arena) == ARENA_FIXED);
  block = arena_first_block(arena);
  CHECK(block != NULL && !arena_block_is_owned(block));
  allocation = arena_alloc(arena, 32);
  CHECK(allocation != NULL && arena_block_contains(block, allocation));
  CHECK(arena_alloc(arena, sizeof(buffer)) == NULL);
  arena_destroy(arena);
  buffer[0] = 42;
  CHECK(buffer[0] == 42);

  arena = arena_create_dynamic(128);
  CHECK(arena != NULL);
  block = arena_feed_block(arena, sizeof(extra), extra);
  CHECK(block != NULL && !arena_block_is_owned(block));
  allocation = arena_alloc_aligned(arena, 32, 1);
  CHECK(allocation != NULL && arena_block_contains(block, allocation));
  CHECK(arena_reserve_block(arena, 512) != NULL);
  arena_destroy(arena);
  extra[0] = 7;
  CHECK(extra[0] == 7);
  return true;
}

static bool child_lifetime(void) {
  arena_t* parent = arena_create_dynamic(4096);
  arena_t* child;
  long double* aligned;
  arena_desc_t desc = {0};
  size_t before;

  CHECK(parent != NULL);
  CHECK(arena_alloc(parent, 32) != NULL);
  before = arena_get_occupied_size(parent);
  desc.size = 128;
  child = arena_create_child(parent, &desc);
  CHECK(child != NULL && arena_get_parent(child) == parent);
  aligned = ARENA_NEW(child, long double);
  CHECK(aligned != NULL && (uintptr_t)aligned % ARENA_ALIGNOF(long double) == 0);
  *aligned = 1.5L;
  CHECK(arena_alloc(child, 32) != NULL);
  CHECK(*aligned == 1.5L);
  CHECK(arena_get_occupied_size(parent) > before);
  arena_destroy(child);
  CHECK(arena_get_occupied_size(parent) == before);
  arena_destroy(parent);
  return true;
}

typedef struct {
  unsigned locks;
  unsigned unlocks;
} lock_log_t;

static void count_lock(void* user_data) { ++((lock_log_t*)user_data)->locks; }
static void count_unlock(void* user_data) { ++((lock_log_t*)user_data)->unlocks; }

static bool mutex_and_name(void) {
  arena_desc_t desc = {0};
  lock_log_t log = {0};
  arena_t* arena;

  desc.mutex.mutex = &log;
  desc.mutex.lock = count_lock;
  CHECK(arena_create_ex(&desc) == NULL);
  desc.mutex.unlock = count_unlock;
  desc.name = "temporary";
  arena = arena_create_ex(&desc);
  CHECK(arena != NULL);
  CHECK(strcmp(arena_get_name(arena), "temporary") == 0);
  arena_set_name(arena, "renamed");
  CHECK(strcmp(arena_get_name(arena), "renamed") == 0);
  CHECK(arena_alloc(arena, 8) != NULL);
  arena_destroy(arena);
  CHECK(log.locks > 0 && log.locks == log.unlocks);
  return true;
}

int main(void) {
  struct test_case { const char* name; bool (*run)(void); };
  static const struct test_case cases[] = {
      {"allocation and copies", allocation_and_copies},
      {"failures and events", failures_and_events},
      {"scopes, growth and clear", scopes_growth_and_clear},
      {"retained blocks", retained_blocks},
      {"realloc preserves contents", realloc_preserves_contents},
      {"supplied buffers and blocks", supplied_buffers_and_blocks},
      {"child lifetime", child_lifetime},
      {"mutex and name", mutex_and_name},
  };
  size_t i;
  for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
    if (!cases[i].run()) {
      fprintf(stderr, "FAIL: %s\n", cases[i].name);
      return 1;
    }
    printf("PASS: %s\n", cases[i].name);
  }
  return 0;
}

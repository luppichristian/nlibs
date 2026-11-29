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

// Define ARENA_IMPLEMENTATION before including this header in exactly one
// translation unit; include it normally in other translation units.

// =========================================================================================
// =========================================================================================
// DECLARATIONS (HEADER)
// =========================================================================================
// =========================================================================================

// Standard headers are included outside of the extern "C" block below.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// -----------------------------------------------------------------------------------------
// Configuration (make sure definitions match the usage and implementation translation units)

// Can be overridden to modify the linkage of the functions.
#ifndef ARENA_API
#  define ARENA_API
#endif

// Alignment operator (requires C11 or C++11)
#if defined(__cplusplus)
#  define ARENA_ALIGNOF(T) alignof(T)
#else
#  define ARENA_ALIGNOF(T) _Alignof(T)
#endif

#ifdef __cplusplus
extern "C" {
#endif

// -----------------------------------------------------------------------------------------
// Types
// -----------------------------------------------------------------------------------------

// Call-site info, forwarded by the ARENA_* macros for debugging / tracking.
typedef struct {
  int lc;               // Line count
  const char* fname;    // Function name
  const char* srcfile;  // Source file
} callsite_t;

#ifdef __cplusplus
#  define ARENA_CALLSITE           \
    callsite_t {                   \
      __LINE__, __func__, __FILE__ \
    }
#else
#  define ARENA_CALLSITE ((callsite_t) {__LINE__, __func__, __FILE__})
#endif

// Base type used for allocations.
typedef struct arena arena_t;

// A contiguous chunk of memory owned by an arena. Opaque: its layout depends on the
// allocation source (heap / parent / supplied buffer). Use the arena_block_* accessors.
typedef struct arena_block arena_block_t;

// Operations that can be reported by the event callback. A nonzero error in
// the event indicates that the operation failed.
typedef enum {
  ARENA_EVENT_CREATE = 1,
  ARENA_EVENT_DESTROY,
  ARENA_EVENT_CLEAR,
  ARENA_EVENT_ALLOC,
  ARENA_EVENT_REALLOC,
  ARENA_EVENT_SCOPE_BEGIN,
  ARENA_EVENT_SCOPE_END,
  ARENA_EVENT_BLOCK_ADD,
  ARENA_EVENT_BLOCK_RELEASE,
} arena_event_type_t;

typedef enum {
  ARENA_ERROR_NONE = 0,
  ARENA_ERROR_INVALID_ARGUMENT,
  ARENA_ERROR_OVERFLOW,
  ARENA_ERROR_OUT_OF_MEMORY,
  ARENA_ERROR_LIMIT,
  ARENA_ERROR_SYSTEM,
} arena_error_t;

// Fields that do not apply to an operation are zero / NULL. `site` is zeroed
// when no allocation call site is available. Copy the event in the callback
// if it is needed after the callback returns; its pointer is only valid then.
typedef struct {
  arena_event_type_t type;
  arena_error_t error;
  arena_t* arena;  // May be NULL, e.g. when creation fails.
  arena_block_t* block;
  void* ptr;         // Allocation or block base, when applicable.
  size_t size;       // Requested size or block size, when applicable.
  size_t alignment;  // Effective allocation alignment, when applicable.
  callsite_t site;
} arena_event_t;

typedef void (*arena_event_callback_t)(const arena_event_t* event, void* user_data);

// Sets the global callback for this linked implementation; NULL disables it.
// Registration is not synchronized: set or replace it only when no arena calls
// can run concurrently, and keep user_data alive until callbacks have finished.
// Delivery is synchronous and may occur while an arena mutex is held. Callbacks
// must not call arena APIs, and must synchronize access to their own state if
// different threads use arenas concurrently. Pointers in an event are borrowed;
// they may be NULL or cease to be valid when the operation completes.
//
ARENA_API void arena_set_event_callback(arena_event_callback_t callback, void* user_data);

// How an arena obtains and grows its blocks.
typedef enum {
  // Grows by appending new blocks when the current one is exhausted.
  // New block size = max(min_block_size, request + overhead). Zero value => default.
  ARENA_DYNAMIC = 0,

  // Exactly one block, allocated at creation. Allocation fails (returns NULL) when full.
  ARENA_FIXED,
} arena_type_t;

typedef uint32_t arena_flags_t;
typedef enum {
  ARENA_FLAG_NONE = 0,
  ARENA_FLAG_ZERO = 1 << 0,               // All returned memory is zeroed (arena_alloc == arena_calloc)
  ARENA_FLAG_KEEP_BLOCKS_CLEAR = 1 << 1,  // arena_clear keeps extra blocks for reuse instead of freeing
  ARENA_FLAG_KEEP_BLOCKS_SCOPE = 1 << 2,  // arena_scope_end keeps extra blocks for reuse instead of freeing
} arena_flag_t;

// An optional user-supplied mutex, type-erased so any threading library can be plugged in.
// Provide both callbacks or neither. The arena never creates or destroys the mutex,
// which must outlive the arena.
// It MUST be recursive (see "Thread safety" below), or be used by exactly one arena
// and never with arena_lock().
typedef struct {
  void* mutex;  // Passed back to lock/unlock.
  void (*lock)(void* mutex);
  void (*unlock)(void* mutex);
} arena_mutex_t;

// Creation parameters. Zero-initialize and set what you need:
//   arena_desc_t d = {0};  ->  dynamic, heap-backed, default block size.
typedef struct {
  arena_type_t type;
  arena_flags_t flags;

  // If set, blocks are allocated from this arena instead of
  // ARENA_MALLOC. The parent must outlive the child
  // and must not be cleared or rewound while the child is in use.
  arena_t* parent;

  // ARENA_FIXED:   total capacity of the single block.
  // ARENA_DYNAMIC: size of the first block (0 => min_block_size).
  size_t size;

  // ARENA_DYNAMIC only: lower bound for every block (0 => ARENA_DEFAULT_MIN_BLOCK_SIZE).
  size_t min_block_size;

  // Hard cap on the total size of all blocks (0 => unlimited). Dynamic arenas only.
  size_t max_size;

  // Default alignment of arena_alloc (0 => ARENA_DEFAULT_ALIGNMENT). Power of two.
  size_t alignment;

  // Optional debug name (NULL => unnamed). Copied, truncated to ARENA_NAME_MAX - 1 bytes.
  const char* name;

  // Optional mutex. Provide both lock/unlock callbacks or neither.
  arena_mutex_t mutex;
} arena_desc_t;

// -----------------------------------------------------------------------------------------
// Creation / destruction

// Generic constructor. `desc == NULL` is equivalent to a zeroed desc.
// Returns NULL on failure.
ARENA_API arena_t* arena_create_ex(const arena_desc_t* desc);

// Convenience constructors (heap-backed unless a parent is given).
ARENA_API arena_t* arena_create(void);                           // dynamic, defaults
ARENA_API arena_t* arena_create_fixed(size_t capacity);          // fixed
ARENA_API arena_t* arena_create_dynamic(size_t min_block_size);  // dynamic
ARENA_API arena_t* arena_create_child(arena_t* parent, const arena_desc_t* desc);

// Wraps user memory as a fixed arena (no allocation, never freed by the arena).
// The arena header is carved out of `buffer`.
ARENA_API arena_t* arena_create_from_buffer(void* buffer, size_t size);

// Resets the arena to empty. Dynamic arenas free all blocks except the first
// (unless ARENA_FLAG_KEEP_BLOCKS_CLEAR).
ARENA_API void arena_clear(arena_t* arena);

// Frees every block and the arena itself. With a parent, memory goes back to the parent
// only if it can be rewound (stack order); otherwise it is reclaimed when the parent is
// cleared/rewound/destroyed. Children must be destroyed before their parent.
ARENA_API void arena_destroy(arena_t* arena);

// -----------------------------------------------------------------------------------------
// Allocation (all return NULL on failure). Zero-sized requests and non-power-of-two
// alignments fail; an alignment of zero selects the arena's default alignment.

ARENA_API void* arena_alloc_at(arena_t* arena, size_t size, size_t align, callsite_t site);
ARENA_API void* arena_calloc_at(arena_t* arena, size_t count, size_t size, size_t align, callsite_t site);
ARENA_API char* arena_strdup_at(arena_t* arena, const char* s, callsite_t site);
ARENA_API void* arena_memdup_at(arena_t* arena, const void* src, size_t size, size_t align, callsite_t site);

// Grow/shrink the most recent allocation in place when possible, otherwise allocate+copy.
// `ptr == NULL` behaves like alloc. Otherwise ptr must be a live allocation
// and old_size its actual size. Never frees: old memory is reclaimed on clear/rewind.
ARENA_API void* arena_realloc_at(arena_t* arena, void* ptr, size_t old_size, size_t new_size, size_t align, callsite_t site);

// -----------------------------------------------------------------------------------------
// Allocation helpers

#define arena_alloc(a, size)              arena_alloc_at((a), (size), 0, ARENA_CALLSITE)
#define arena_alloc_aligned(a, s, al)     arena_alloc_at((a), (s), (al), ARENA_CALLSITE)
#define arena_calloc(a, n, size)          arena_calloc_at((a), (n), (size), 0, ARENA_CALLSITE)
#define arena_realloc(a, p, o, n)         arena_realloc_at((a), (p), (o), (n), 0, ARENA_CALLSITE)
#define arena_strdup(a, s)                arena_strdup_at((a), (s), ARENA_CALLSITE)
#define arena_memdup(a, src, size, align) arena_memdup_at((a), (src), (size), (align), ARENA_CALLSITE)

// Typed helpers (zeroed). Usage: Foo* f = ARENA_NEW(arena, Foo);
#define ARENA_NEW(a, T) \
  ((T*)arena_calloc_at((a), 1, sizeof(T), ARENA_ALIGNOF(T), ARENA_CALLSITE))
#define ARENA_NEW_ARRAY(a, T, n) \
  ((T*)arena_calloc_at((a), (n), sizeof(T), ARENA_ALIGNOF(T), ARENA_CALLSITE))

// -----------------------------------------------------------------------------------------
// Scopes

// Scopes are tracked inside the arena: no handle to carry around. Internally, begin stores a
// small record (saved block + used offset + link to the enclosing scope) in the arena
// itself, so there is no separate stack to size or allocate.
//
// arena_scope_end() ends the innermost open scope and releases everything allocated since
// the matching begin, including the record. Blocks added during the scope are freed
// (or kept, with ARENA_FLAG_KEEP_BLOCKS_SCOPE). Scopes nest and are strictly LIFO.
//
//   arena_scope_begin(a);
//     tmp = arena_alloc(a, 1024);
//     arena_scope_begin(a);
//       more = arena_alloc(a, 64);
//     arena_scope_end(a);   // frees `more`
//   arena_scope_end(a);     // frees `tmp`
//
// Returns false if the record cannot be allocated, e.g. a full
// fixed arena. In that case no scope is opened and you must not call arena_scope_end.
ARENA_API bool arena_scope_begin(arena_t* arena);

// Ending with no open scope is a no-op (asserts in debug).
ARENA_API void arena_scope_end(arena_t* arena);

// Number of currently open scopes. Handy for asserting balance at function boundaries.
ARENA_API size_t arena_scope_depth(const arena_t* arena);

// Optional RAII-style helper: runs the body once between begin and end. If the scope cannot
// be opened, the body is skipped. `a` is evaluated more than once.
// The body must NOT exit early with break/return/goto, or the scope is never ended.
#define ARENA_CONCAT_(x, y) x##y
#define ARENA_CONCAT(x, y)  ARENA_CONCAT_(x, y)
#define ARENA_SCOPE(a)                                                               \
  for (int ARENA_CONCAT(arena_scope_once_, __LINE__) = arena_scope_begin(a) ? 1 : 0; \
       ARENA_CONCAT(arena_scope_once_, __LINE__);                                    \
       ARENA_CONCAT(arena_scope_once_, __LINE__) = 0, arena_scope_end(a))

// arena_clear() and arena_destroy() discard all open scopes.

// -----------------------------------------------------------------------------------------
// Blocks

// Iteration: blocks form a singly linked list, oldest first.
ARENA_API arena_block_t* arena_first_block(const arena_t* arena);
ARENA_API arena_block_t* arena_current_block(const arena_t* arena);  // the one allocating now
ARENA_API arena_block_t* arena_block_next(const arena_block_t* block);
ARENA_API size_t arena_block_count(const arena_t* arena);

// Inspection.
ARENA_API void* arena_block_base(const arena_block_t* block);   // first usable byte
ARENA_API size_t arena_block_size(const arena_block_t* block);  // usable bytes (reserved)
ARENA_API size_t arena_block_used(const arena_block_t* block);
// Accessible bytes, not resident-memory usage. Equal to the block size.
ARENA_API size_t arena_block_committed(const arena_block_t* block);
ARENA_API size_t arena_block_available(const arena_block_t* block);
ARENA_API bool arena_block_contains(const arena_block_t* block, const void* ptr);
ARENA_API bool arena_block_is_owned(const arena_block_t* block);

// Manually reserve a block with at least `size` usable bytes and make it current.
// The allocated block is owned by the arena.
ARENA_API arena_block_t* arena_reserve_block(arena_t* arena, size_t size);

// Manually give a block to the arena that can be used for allocation.
// The allocated block is not owned by the arena.
ARENA_API arena_block_t* arena_feed_block(arena_t* arena, size_t size, void* buff);

// Same as free, but all blocks are released (ignores ARENA_FLAG_KEEP_BLOCKS_CLEAR and ARENA_FLAG_KEEP_BLOCKS_SCOPE)
// Also clears the arena of course.
ARENA_API void arena_release_blocks(arena_t* arena);

// -----------------------------------------------------------------------------------------
// Getters

ARENA_API bool arena_is_empty(const arena_t* arena);
ARENA_API size_t arena_get_total_size(const arena_t* arena);      // sum of block sizes
ARENA_API size_t arena_get_occupied_size(const arena_t* arena);   // sum of used
ARENA_API size_t arena_get_available_size(const arena_t* arena);  // free in existing blocks
ARENA_API size_t arena_get_committed_size(const arena_t* arena);  // sum of committed bytes

// These are mostly static (don't usually change)
ARENA_API arena_type_t arena_get_type(const arena_t* arena);
ARENA_API arena_t* arena_get_parent(const arena_t* arena);

// -----------------------------------------------------------------------------------------
// Locking

ARENA_API void arena_lock(arena_t* arena);
ARENA_API void arena_unlock(arena_t* arena);

// -----------------------------------------------------------------------------------------
// Names (for debugging)

// Never returns NULL: unnamed arenas return "". The pointer stays valid until the arena is
// renamed or destroyed. If another thread may rename it, hold arena_lock() across both
// this call and the copy; the getter's internal lock is released before it returns.
ARENA_API const char* arena_get_name(const arena_t* arena);

// Copies `name` (NULL clears it), truncated to the internal max.
ARENA_API void arena_set_name(arena_t* arena, const char* name);

// -----------------------------------------------------------------------------------------
// Thread safety

//  * Functions that operate on an arena call its mutex callbacks when provided.
//  Without callbacks, the arena does not synchronize access.
//  This includes allocation, scopes, block management, and getters. Arguments
//  must still remain valid until the function acquires the lock.
//
//  * Sequences are NOT atomic unless you hold arena_lock(). A block pointer is
//  borrowed: if another thread might release it, hold the arena lock while
//  obtaining and using it, including for a single arena_block_* accessor.
//  Protect block iteration the same way if another thread may change the list.
//
//  * Scopes are per-arena and LIFO, not per-thread. Two threads sharing one arena and
//  interleaving scope_begin/scope_end will release each other's memory. Prefer one
//  (child) arena per thread for scoped work, and use a locked parent only to feed their
//  blocks.
//
//  * Parent/child: a child that gets a block from a locked parent takes the parent's lock
//  inside its own (lock order: child, then parent). Never lock a parent and then a
//  child while another thread does the opposite. If parent and child share one
//  mutex, it must be recursive.
//
//  * arena_destroy() must not run concurrently with any other use of that arena.
//  The caller retains ownership of the mutex.
//
//  * The lock is held while the arena calls its allocator (ARENA_MALLOC & co or the
//  parent arena), so a slow block allocation stalls other users of the
//  same arena. The event callback may also run under the lock (see its contract above).

// =========================================================================================
// =========================================================================================
// IMPLEMENTATION
// =========================================================================================
// =========================================================================================

#ifdef ARENA_IMPLEMENTATION

#  include <string.h>

// MSVC's stddef.h does not provide max_align_t. This union covers the
// fundamental types used for allocator alignment on that compiler.
#  if defined(_MSC_VER) && !defined(__clang__)
typedef union {
  long long integer;
  long double floating;
  void* pointer;
  void (*function)(void);
} arena_max_align_t;
#  else
typedef max_align_t arena_max_align_t;
#  endif

// -----------------------------------------------------------------------------------------
// Internal configuration

// Base allocator for arena metadata and heap-backed blocks.
// Override all three (or none) before including this header.
// On Emscripten, use -sABORTING_MALLOC=0 (or non-aborting custom allocators)
// if allocation failures should return NULL instead of terminating the program.
#  ifndef ARENA_MALLOC
#    include <stdlib.h>
#    define ARENA_MALLOC(size) malloc(size)
#  endif
#  ifndef ARENA_CALLOC
#    include <stdlib.h>
#    define ARENA_CALLOC(n, size) calloc((n), (size))
#  endif
#  ifndef ARENA_FREE
#    include <stdlib.h>
#    define ARENA_FREE(ptr) free(ptr)
#  endif

// Max length of an arena name in bytes, including the terminating NUL.
#  ifndef ARENA_NAME_MAX
#    define ARENA_NAME_MAX 32
#  endif

// Default values
#  ifndef ARENA_DEFAULT_ALIGNMENT
#    define ARENA_DEFAULT_ALIGNMENT 16
#  endif
#  ifndef ARENA_DEFAULT_MIN_BLOCK_SIZE
#    define ARENA_DEFAULT_MIN_BLOCK_SIZE (64u * 1024u)
#  endif

// Assertions
#  ifndef ARENA_ASSERT
#    include <assert.h>
#    define ARENA_ASSERT(x) assert(x)
#  endif

typedef enum {
  ARENA_TOTAL,
  ARENA_USED,
  ARENA_AVAILABLE,
  ARENA_COMMITTED
} arena_sum_kind_t;

typedef struct arena_scope {
  struct arena_scope* prev;
  arena_block_t* block;
  arena_block_t* tail;
  size_t used;
  void* last_ptr;
  size_t last_size;
} arena_scope_t;

struct arena_block {
  arena_t* owner;
  arena_block_t* next;
  unsigned char* base;
  size_t size;
  size_t used;
  size_t committed;
  void* last_ptr;
  size_t last_size;
  bool owned;
  bool in_buffer;
  bool from_parent;
  arena_block_t* parent_previous_block;
  size_t parent_previous_used;
  void* parent_previous_last_ptr;
  size_t parent_previous_last_size;
};

struct arena {
  arena_type_t type;
  arena_t* parent;
  uint32_t flags;
  size_t min_block_size;
  size_t max_size;
  size_t alignment;
  arena_block_t* first;
  arena_block_t* current;
  arena_scope_t* scope;
  size_t scope_depth;
  arena_mutex_t mutex;
  bool in_buffer;
  char name[ARENA_NAME_MAX];
};

// One callback and context per implementation translation unit.
static arena_event_callback_t arena_event_callback;
static void* arena_event_user_data;

ARENA_API void arena_set_event_callback(arena_event_callback_t callback, void* user_data) {
  arena_event_callback = callback;
  arena_event_user_data = callback ? user_data : NULL;
}

// Called by allocator operations when they are implemented.
static inline void arena_emit_event(const arena_event_t* event) {
  if (arena_event_callback) {
    arena_event_callback(event, arena_event_user_data);
  }
}

static bool arena_add(size_t a, size_t b, size_t* out) {
  ARENA_ASSERT(out != NULL);
  if (a > SIZE_MAX - b) {
    return false;
  }
  *out = a + b;
  return true;
}

static bool arena_power_of_two(size_t n) {
  return n && !(n & (n - 1));
}

static callsite_t arena_no_site(void) {
  callsite_t site;
  memset(&site, 0, sizeof(site));
  return site;
}

static void arena_event(arena_event_type_t type, arena_error_t error, arena_t* arena, arena_block_t* block, void* ptr, size_t size, size_t align, callsite_t site) {
  arena_event_t event;
  memset(&event, 0, sizeof(event));
  event.type = type;
  event.error = error;
  event.arena = arena;
  event.block = block;
  event.ptr = ptr;
  event.size = size;
  event.alignment = align;
  event.site = site;
  arena_emit_event(&event);
}

ARENA_API void arena_lock(arena_t* arena) {
  if (arena && arena->mutex.lock) {
    arena->mutex.lock(arena->mutex.mutex);
  }
}

ARENA_API void arena_unlock(arena_t* arena) {
  if (arena && arena->mutex.unlock) {
    arena->mutex.unlock(arena->mutex.mutex);
  }
}

static void arena_name(arena_t* arena, const char* name) {
  size_t n = name ? strlen(name) : 0;
  ARENA_ASSERT(arena != NULL);
  ARENA_ASSERT(ARENA_NAME_MAX > 0);
  if (n >= ARENA_NAME_MAX) {
    n = ARENA_NAME_MAX - 1;
  }
  if (n) {
    memmove(arena->name, name, n);
  }
  arena->name[n] = '\0';
}

static size_t arena_total(const arena_t* arena) {
  size_t total = 0;
  const arena_block_t* block;
  ARENA_ASSERT(arena != NULL);
  for (block = arena->first; block; block = block->next) {
    ARENA_ASSERT(block->owner == arena);
    ARENA_ASSERT(block->used <= block->size);
    total += block->size;
  }
  return total;
}

static void* arena_allocate(arena_t*, size_t, size_t, bool, arena_error_t*);

// Rewind a parent's allocation only while it is still the most recent one.
static void arena_parent_release(arena_t* parent, arena_block_t* child_block) {
  arena_block_t* block;
  ARENA_ASSERT(parent != NULL);
  ARENA_ASSERT(child_block != NULL);
  ARENA_ASSERT(child_block->owned && child_block->from_parent);
  arena_lock(parent);
  block = parent->current;
  if (block && block->last_ptr == child_block->base && block->last_size == child_block->size &&
      (uintptr_t)child_block->base + child_block->size == (uintptr_t)block->base + block->used) {
    block->used = block == child_block->parent_previous_block ? child_block->parent_previous_used : 0;
    block->last_ptr = NULL;
    block->last_size = 0;
    if (child_block->parent_previous_block) {
      parent->current = child_block->parent_previous_block;
      parent->current->last_ptr = child_block->parent_previous_last_ptr;
      parent->current->last_size = child_block->parent_previous_last_size;
    }
  }
  arena_unlock(parent);
}

static void arena_free_block(arena_t* arena, arena_block_t* block) {
  ARENA_ASSERT(arena != NULL);
  ARENA_ASSERT(block != NULL);
  ARENA_ASSERT(block->owner == arena);
  ARENA_ASSERT(block->used <= block->size);
  ARENA_ASSERT(!block->from_parent || (block->owned && arena->parent != NULL));
  arena_event(ARENA_EVENT_BLOCK_RELEASE, ARENA_ERROR_NONE, arena, block, block->base, block->size, 0, arena_no_site());
  if (block->owned) {
    if (block->from_parent) {
      arena_parent_release(arena->parent, block);
    } else {
      ARENA_FREE(block->base);
    }
  }
  if (!block->in_buffer) {
    ARENA_FREE(block);
  }
}

static arena_block_t* arena_make_block(arena_t* arena, size_t size, void* supplied, arena_error_t* error) {
  arena_block_t* block;
  size_t total;
  void* base = supplied;
  ARENA_ASSERT(arena != NULL);
  ARENA_ASSERT(error != NULL);
  total = arena_total(arena);
  if (!size || !arena_add(total, size, &total)) {
    *error = ARENA_ERROR_OVERFLOW;
    return NULL;
  }
  if (arena->max_size && total > arena->max_size) {
    *error = ARENA_ERROR_LIMIT;
    return NULL;
  }
  block = (arena_block_t*)ARENA_CALLOC(1, sizeof(*block));
  if (!block) {
    *error = ARENA_ERROR_OUT_OF_MEMORY;
    return NULL;
  }
  if (!supplied) {
    if (arena->parent) {
      arena_lock(arena->parent);
      block->parent_previous_block = arena->parent->current;
      if (block->parent_previous_block) {
        block->parent_previous_used = block->parent_previous_block->used;
        block->parent_previous_last_ptr = block->parent_previous_block->last_ptr;
        block->parent_previous_last_size = block->parent_previous_block->last_size;
      }
      // This is internal backing storage, not an allocation returned by the
      // parent. Zeroing it here could destroy an overlapping copy source.
      base = arena_allocate(arena->parent, size, ARENA_ALIGNOF(arena_max_align_t), false, error);
      arena_unlock(arena->parent);
      block->from_parent = true;
    } else {
      base = ARENA_MALLOC(size);
    }
    if (!base) {
      if (*error == ARENA_ERROR_NONE) {
        *error = ARENA_ERROR_OUT_OF_MEMORY;
      }
      ARENA_FREE(block);
      return NULL;
    }
  }
  block->owner = arena;
  block->base = (unsigned char*)base;
  block->size = size;
  block->owned = supplied == NULL;
  block->committed = size;
  if (!arena->first) {
    arena->first = block;
  } else {
    arena_block_t* tail = arena->first;
    while (tail->next) {
      tail = tail->next;
    }
    tail->next = block;
  }
  arena->current = block;
  arena_event(ARENA_EVENT_BLOCK_ADD, ARENA_ERROR_NONE, arena, block, base, size, 0, arena_no_site());
  return block;
}

static void* arena_try_block(arena_t* arena, arena_block_t* block, size_t size, size_t align, arena_error_t* error) {
  uintptr_t address, aligned;
  size_t offset, end;
  ARENA_ASSERT(arena != NULL);
  ARENA_ASSERT(block != NULL);
  ARENA_ASSERT(error != NULL);
  ARENA_ASSERT(block->owner == arena);
  ARENA_ASSERT(block->used <= block->size);
  ARENA_ASSERT(arena_power_of_two(align));
  address = (uintptr_t)block->base + block->used;
  if (address > UINTPTR_MAX - (align - 1)) {
    *error = ARENA_ERROR_OVERFLOW;
    return NULL;
  }
  aligned = (address + align - 1) & ~(uintptr_t)(align - 1);
  offset = (size_t)(aligned - (uintptr_t)block->base);
  if (!arena_add(offset, size, &end)) {
    *error = ARENA_ERROR_OVERFLOW;
    return NULL;
  }
  if (end > block->size) {
    return NULL;
  }
  block->used = end;
  block->last_ptr = (void*)aligned;
  block->last_size = size;
  arena->current = block;
  return (void*)aligned;
}

static void* arena_allocate(arena_t* arena, size_t size, size_t align, bool zero, arena_error_t* error) {
  arena_block_t* block;
  void* result;
  size_t needed, block_size;
  ARENA_ASSERT(arena != NULL);
  ARENA_ASSERT(error != NULL);
  *error = ARENA_ERROR_NONE;
  if (!size || !arena_power_of_two(align)) {
    *error = ARENA_ERROR_INVALID_ARGUMENT;
    return NULL;
  }
  for (block = arena->current; block; block = block->next) {
    result = arena_try_block(arena, block, size, align, error);
    if (result) {
      if (zero) {
        memset(result, 0, size);
      }
      return result;
    }
    if (*error != ARENA_ERROR_NONE) {
      return NULL;
    }
  }
  if (arena->type == ARENA_FIXED) {
    *error = ARENA_ERROR_LIMIT;
    return NULL;
  }
  if (!arena_add(size, align - 1, &needed)) {
    *error = ARENA_ERROR_OVERFLOW;
    return NULL;
  }
  block_size = needed > arena->min_block_size ? needed : arena->min_block_size;
  block = arena_make_block(arena, block_size, NULL, error);
  if (!block) {
    return NULL;
  }
  result = arena_try_block(arena, block, size, align, error);
  if (result && zero) {
    memset(result, 0, size);
  }
  return result;
}

ARENA_API arena_t* arena_create_ex(const arena_desc_t* desc) {
  arena_desc_t defaults;
  arena_t* arena;
  arena_error_t error = ARENA_ERROR_NONE;
  size_t size;
  if (!desc) {
    memset(&defaults, 0, sizeof(defaults));
    desc = &defaults;
  }
  if ((desc->type != ARENA_DYNAMIC && desc->type != ARENA_FIXED) ||
      (!!desc->mutex.lock != !!desc->mutex.unlock) ||
      (desc->alignment && !arena_power_of_two(desc->alignment)) ||
      (desc->type == ARENA_FIXED && !desc->size)) {
    error = ARENA_ERROR_INVALID_ARGUMENT;
    goto fail_noarena;
  }
  arena = (arena_t*)ARENA_CALLOC(1, sizeof(*arena));
  if (!arena) {
    error = ARENA_ERROR_OUT_OF_MEMORY;
    goto fail_noarena;
  }
  arena->type = desc->type;
  arena->parent = desc->parent;
  arena->mutex = desc->mutex;
  arena->flags = desc->flags;
  arena->max_size = desc->type == ARENA_DYNAMIC ? desc->max_size : 0;
  arena->min_block_size = desc->min_block_size ? desc->min_block_size : ARENA_DEFAULT_MIN_BLOCK_SIZE;
  arena->alignment = desc->alignment ? desc->alignment : ARENA_DEFAULT_ALIGNMENT;
  if (!arena_power_of_two(arena->alignment) || !arena->min_block_size) {
    error = ARENA_ERROR_INVALID_ARGUMENT;
    ARENA_FREE(arena);
    goto fail_noarena;
  }
  arena_name(arena, desc->name);
  size = desc->size ? desc->size : arena->min_block_size;
  if (!arena_make_block(arena, size, NULL, &error)) {
    ARENA_FREE(arena);
    goto fail_noarena;
  }
  arena_event(ARENA_EVENT_CREATE, ARENA_ERROR_NONE, arena, NULL, NULL, size, 0, arena_no_site());
  return arena;
fail_noarena:
  arena_event(ARENA_EVENT_CREATE, error, NULL, NULL, NULL, desc->size, 0, arena_no_site());
  return NULL;
}

ARENA_API arena_t* arena_create(void) {
  return arena_create_ex(NULL);
}

ARENA_API arena_t* arena_create_fixed(size_t capacity) {
  arena_desc_t desc;
  memset(&desc, 0, sizeof(desc));
  desc.type = ARENA_FIXED;
  desc.size = capacity;
  return arena_create_ex(&desc);
}

ARENA_API arena_t* arena_create_dynamic(size_t min_block_size) {
  arena_desc_t desc;
  memset(&desc, 0, sizeof(desc));
  desc.min_block_size = min_block_size;
  return arena_create_ex(&desc);
}

ARENA_API arena_t* arena_create_child(arena_t* parent, const arena_desc_t* desc) {
  arena_desc_t copy;
  if (!parent) {
    arena_event(ARENA_EVENT_CREATE, ARENA_ERROR_INVALID_ARGUMENT, NULL, NULL, NULL, 0, 0, arena_no_site());
    return NULL;
  }
  if (desc) {
    copy = *desc;
  } else {
    memset(&copy, 0, sizeof(copy));
  }
  copy.parent = parent;
  return arena_create_ex(&copy);
}

ARENA_API arena_t* arena_create_from_buffer(void* buffer, size_t size) {
  uintptr_t base = (uintptr_t)buffer, ap, bp, data;
  size_t a = ARENA_ALIGNOF(arena_t), b = ARENA_ALIGNOF(arena_block_t);
  arena_t* arena;
  arena_block_t* block;
  if (!buffer || base > UINTPTR_MAX - size || base > UINTPTR_MAX - (a - 1)) {
    goto invalid;
  }
  ap = (base + a - 1) & ~(uintptr_t)(a - 1);
  if (ap > base + size || sizeof(*arena) > base + size - ap) {
    goto invalid;
  }
  if (ap + sizeof(*arena) > UINTPTR_MAX - (b - 1)) {
    goto invalid;
  }
  bp = (ap + sizeof(*arena) + b - 1) & ~(uintptr_t)(b - 1);
  if (bp > base + size || sizeof(*block) >= base + size - bp) {
    goto invalid;
  }
  data = bp + sizeof(*block);
  arena = (arena_t*)ap;
  block = (arena_block_t*)bp;
  memset(arena, 0, sizeof(*arena));
  memset(block, 0, sizeof(*block));
  arena->type = ARENA_FIXED;
  arena->alignment = ARENA_DEFAULT_ALIGNMENT;
  arena->min_block_size = ARENA_DEFAULT_MIN_BLOCK_SIZE;
  arena->in_buffer = true;
  arena->first = arena->current = block;
  block->owner = arena;
  block->base = (unsigned char*)data;
  block->size = (size_t)(base + size - data);
  block->committed = block->size;
  block->in_buffer = true;
  arena_event(ARENA_EVENT_BLOCK_ADD, ARENA_ERROR_NONE, arena, block, block->base, block->size, 0, arena_no_site());
  arena_event(ARENA_EVENT_CREATE, ARENA_ERROR_NONE, arena, block, NULL, size, 0, arena_no_site());
  return arena;
invalid:
  arena_event(ARENA_EVENT_CREATE, ARENA_ERROR_INVALID_ARGUMENT, NULL, NULL, NULL, size, 0, arena_no_site());
  return NULL;
}

static void arena_clear_blocks(arena_t* arena, bool keep_first, bool keep_all) {
  arena_block_t* block;
  arena_block_t* next;
  arena_block_t* to_free = NULL;
  arena_block_t* first;
  ARENA_ASSERT(arena != NULL);
  block = arena->first;
  first = keep_first || keep_all ? block : NULL;
  while (block) {
    next = block->next;
    if (keep_all || (keep_first && block == first)) {
      block->used = 0;
      block->last_ptr = NULL;
      block->last_size = 0;
      if (!keep_all) {
        block->next = NULL;
      }
    } else {
      block->next = to_free;
      to_free = block;
    }
    block = next;
  }
  while (to_free) {
    next = to_free->next;
    arena_free_block(arena, to_free);
    to_free = next;
  }
  arena->first = arena->current = first;
  arena->scope = NULL;
  arena->scope_depth = 0;
}

ARENA_API void arena_clear(arena_t* arena) {
  if (!arena) {
    return;
  }
  arena_lock(arena);
  arena_clear_blocks(arena, true, (arena->flags & ARENA_FLAG_KEEP_BLOCKS_CLEAR) != 0);
  arena_event(ARENA_EVENT_CLEAR, ARENA_ERROR_NONE, arena, NULL, NULL, 0, 0, arena_no_site());
  arena_unlock(arena);
}

ARENA_API void arena_release_blocks(arena_t* arena) {
  if (!arena) {
    return;
  }
  arena_lock(arena);
  arena_clear_blocks(arena, false, false);
  arena_event(ARENA_EVENT_CLEAR, ARENA_ERROR_NONE, arena, NULL, NULL, 0, 0, arena_no_site());
  arena_unlock(arena);
}

ARENA_API void arena_destroy(arena_t* arena) {
  bool in_buffer;
  if (!arena) {
    return;
  }
  arena_lock(arena);
  in_buffer = arena->in_buffer;
  arena_clear_blocks(arena, false, false);
  arena_event(ARENA_EVENT_DESTROY, ARENA_ERROR_NONE, arena, NULL, NULL, 0, 0, arena_no_site());
  arena_unlock(arena);
  if (!in_buffer) {
    ARENA_FREE(arena);
  }
}

static void* arena_alloc_public(arena_t* arena, size_t size, size_t align, bool zero, callsite_t site, arena_event_type_t type) {
  arena_error_t error = ARENA_ERROR_NONE;
  void* result = NULL;
  if (!arena) {
    error = ARENA_ERROR_INVALID_ARGUMENT;
  } else {
    arena_lock(arena);
    if (!align) {
      align = arena->alignment;
    }
    result = arena_allocate(arena, size, align, zero || (arena->flags & ARENA_FLAG_ZERO), &error);
  }
  arena_event(type, error, arena, result ? arena->current : NULL, result, size, align, site);
  if (arena) {
    arena_unlock(arena);
  }
  return result;
}

ARENA_API void* arena_alloc_at(arena_t* arena, size_t size, size_t align, callsite_t site) {
  return arena_alloc_public(arena, size, align, false, site, ARENA_EVENT_ALLOC);
}
ARENA_API void* arena_calloc_at(arena_t* arena, size_t count, size_t size, size_t align, callsite_t site) {
  if (size && count > SIZE_MAX / size) {
    arena_event(ARENA_EVENT_ALLOC, ARENA_ERROR_OVERFLOW, arena, NULL, NULL, size, align, site);
    return NULL;
  }
  return arena_alloc_public(arena, count * size, align, true, site, ARENA_EVENT_ALLOC);
}
static void* arena_copy_public(arena_t* arena, const void* src, size_t size, size_t align, callsite_t site, bool string) {
  arena_error_t error = ARENA_ERROR_NONE;
  void* result = NULL;
  if (!arena || !src) {
    error = ARENA_ERROR_INVALID_ARGUMENT;
  } else {
    arena_lock(arena);
    if (!align) {
      align = arena->alignment;
    }
    if (string) {
      size = strlen((const char*)src);
      if (size == SIZE_MAX) {
        error = ARENA_ERROR_OVERFLOW;
      } else {
        ++size;
      }
    }
    if (error == ARENA_ERROR_NONE) {
      result = arena_allocate(arena, size, align, false, &error);
    }
    if (result) {
      memmove(result, src, size);
    }
  }
  arena_event(ARENA_EVENT_ALLOC, error, arena, result ? arena->current : NULL, result, size, align, site);
  if (arena && src) {
    arena_unlock(arena);
  }
  return result;
}
ARENA_API char* arena_strdup_at(arena_t* arena, const char* s, callsite_t site) {
  return (char*)arena_copy_public(arena, s, 0, 1, site, true);
}
ARENA_API void* arena_memdup_at(arena_t* arena, const void* src, size_t size, size_t align, callsite_t site) {
  return arena_copy_public(arena, src, size, align, site, false);
}

ARENA_API void* arena_realloc_at(arena_t* arena, void* ptr, size_t old_size, size_t new_size, size_t align, callsite_t site) {
  arena_error_t error = ARENA_ERROR_NONE;
  arena_block_t* block;
  void* result = NULL;
  size_t offset, end;
  if (!arena) {
    error = ARENA_ERROR_INVALID_ARGUMENT;
    goto done;
  }
  arena_lock(arena);
  if (!align) {
    align = arena->alignment;
  }
  if (!new_size || !arena_power_of_two(align)) {
    error = ARENA_ERROR_INVALID_ARGUMENT;
    goto unlock;
  }
  block = arena->current;
  if (ptr && block && block->last_ptr == ptr && block->last_size == old_size &&
      ((uintptr_t)ptr & (align - 1)) == 0) {
    offset = (size_t)((unsigned char*)ptr - block->base);
    if (!arena_add(offset, new_size, &end)) {
      error = ARENA_ERROR_OVERFLOW;
      goto unlock;
    }
    if (end <= block->size) {
      if ((arena->flags & ARENA_FLAG_ZERO) && new_size > old_size) {
        memset((unsigned char*)ptr + old_size, 0, new_size - old_size);
      }
      block->used = end;
      block->last_size = new_size;
      result = ptr;
      goto unlock;
    }
  }
  result = arena_allocate(arena, new_size, align, (arena->flags & ARENA_FLAG_ZERO) != 0, &error);
  if (result && ptr) {
    memcpy(result, ptr, old_size < new_size ? old_size : new_size);
  }
unlock:
  arena_event(ARENA_EVENT_REALLOC, error, arena, result ? arena->current : NULL, result, new_size, align, site);
  arena_unlock(arena);
  return result;
done:
  arena_event(ARENA_EVENT_REALLOC, error, arena, NULL, NULL, new_size, align, site);
  return NULL;
}

ARENA_API bool arena_scope_begin(arena_t* arena) {
  arena_scope_t saved, *scope;
  arena_error_t error = ARENA_ERROR_NONE;
  if (!arena) {
    arena_event(ARENA_EVENT_SCOPE_BEGIN, ARENA_ERROR_INVALID_ARGUMENT, NULL, NULL, NULL, 0, 0, arena_no_site());
    return false;
  }
  arena_lock(arena);
  saved.prev = arena->scope;
  saved.block = arena->current;
  saved.tail = arena->first;
  while (saved.tail && saved.tail->next) {
    saved.tail = saved.tail->next;
  }
  saved.used = saved.block ? saved.block->used : 0;
  saved.last_ptr = saved.block ? saved.block->last_ptr : NULL;
  saved.last_size = saved.block ? saved.block->last_size : 0;
  scope = (arena_scope_t*)arena_allocate(arena, sizeof(*scope), ARENA_ALIGNOF(arena_scope_t), (arena->flags & ARENA_FLAG_ZERO) != 0, &error);
  if (scope) {
    *scope = saved;
    arena->scope = scope;
    ++arena->scope_depth;
  }
  arena_event(ARENA_EVENT_SCOPE_BEGIN, error, arena, scope ? arena->current : NULL, NULL, 0, 0, arena_no_site());
  arena_unlock(arena);
  return scope != NULL;
}

ARENA_API void arena_scope_end(arena_t* arena) {
  arena_scope_t saved;
  arena_block_t* block;
  arena_block_t* next;
  arena_block_t* to_free = NULL;
  bool keep;
  if (!arena) {
    return;
  }
  arena_lock(arena);
  if (!arena->scope) {
    arena_event(ARENA_EVENT_SCOPE_END, ARENA_ERROR_INVALID_ARGUMENT, arena, NULL, NULL, 0, 0, arena_no_site());
    arena_unlock(arena);
    ARENA_ASSERT(!"arena_scope_end without matching begin");
    return;
  }
  saved = *arena->scope;
  ARENA_ASSERT(arena->scope_depth > 0);
  ARENA_ASSERT(!saved.block || saved.used <= saved.block->size);
  keep = (arena->flags & ARENA_FLAG_KEEP_BLOCKS_SCOPE) != 0;
  block = saved.block ? saved.block->next : arena->first;
  while (block) {
    block->used = 0;
    block->last_ptr = NULL;
    block->last_size = 0;
    if (block == saved.tail) {
      break;
    }
    block = block->next;
  }
  block = saved.tail ? saved.tail->next : arena->first;
  if (!keep) {
    if (saved.tail) {
      saved.tail->next = NULL;
    } else {
      arena->first = NULL;
    }
  }
  while (block) {
    next = block->next;
    if (keep) {
      block->used = 0;
      block->last_ptr = NULL;
      block->last_size = 0;
    } else {
      block->next = to_free;
      to_free = block;
    }
    block = next;
  }
  while (to_free) {
    next = to_free->next;
    arena_free_block(arena, to_free);
    to_free = next;
  }
  if (saved.block) {
    saved.block->used = saved.used;
    saved.block->last_ptr = saved.last_ptr;
    saved.block->last_size = saved.last_size;
  }
  arena->current = saved.block ? saved.block : arena->first;
  arena->scope = saved.prev;
  --arena->scope_depth;
  arena_event(ARENA_EVENT_SCOPE_END, ARENA_ERROR_NONE, arena, saved.block, NULL, 0, 0, arena_no_site());
  arena_unlock(arena);
}

ARENA_API size_t arena_scope_depth(const arena_t* arena) {
  size_t result;
  if (!arena) {
    return 0;
  }
  arena_lock((arena_t*)arena);
  result = arena->scope_depth;
  arena_unlock((arena_t*)arena);
  return result;
}

ARENA_API arena_block_t* arena_reserve_block(arena_t* arena, size_t size) {
  arena_error_t error = ARENA_ERROR_NONE;
  arena_block_t* result = NULL;
  if (!arena || !size) {
    error = ARENA_ERROR_INVALID_ARGUMENT;
  } else {
    arena_lock(arena);
    if (arena->type == ARENA_FIXED && arena->first) {
      error = ARENA_ERROR_LIMIT;
    } else {
      result = arena_make_block(arena, size, NULL, &error);
    }
  }
  if (!result) {
    arena_event(ARENA_EVENT_BLOCK_ADD, error, arena, NULL, NULL, size, 0, arena_no_site());
  }
  if (arena && size) {
    arena_unlock(arena);
  }
  return result;
}

ARENA_API arena_block_t* arena_feed_block(arena_t* arena, size_t size, void* buff) {
  arena_error_t error = ARENA_ERROR_NONE;
  arena_block_t* result = NULL;
  if (!arena || !size || !buff) {
    error = ARENA_ERROR_INVALID_ARGUMENT;
  } else {
    arena_lock(arena);
    if (arena->type == ARENA_FIXED && arena->first) {
      error = ARENA_ERROR_LIMIT;
    } else {
      result = arena_make_block(arena, size, buff, &error);
    }
  }
  if (!result) {
    arena_event(ARENA_EVENT_BLOCK_ADD, error, arena, NULL, NULL, size, 0, arena_no_site());
  }
  if (arena && size && buff) {
    arena_unlock(arena);
  }
  return result;
}

ARENA_API arena_block_t* arena_first_block(const arena_t* arena) {
  arena_block_t* result;
  if (!arena) {
    return NULL;
  }
  arena_lock((arena_t*)arena);
  result = arena->first;
  arena_unlock((arena_t*)arena);
  return result;
}

ARENA_API arena_block_t* arena_current_block(const arena_t* arena) {
  arena_block_t* result;
  if (!arena) {
    return NULL;
  }
  arena_lock((arena_t*)arena);
  result = arena->current;
  arena_unlock((arena_t*)arena);
  return result;
}

ARENA_API arena_block_t* arena_block_next(const arena_block_t* block) {
  arena_block_t* result;
  arena_t* owner;
  if (!block) {
    return NULL;
  }
  owner = block->owner;
  arena_lock(owner);
  result = block->next;
  arena_unlock(owner);
  return result;
}

ARENA_API size_t arena_block_count(const arena_t* arena) {
  size_t count = 0;
  const arena_block_t* block;
  if (!arena) {
    return 0;
  }
  arena_lock((arena_t*)arena);
  for (block = arena->first; block; block = block->next) {
    ++count;
  }
  arena_unlock((arena_t*)arena);
  return count;
}

ARENA_API void* arena_block_base(const arena_block_t* block) {
  void* result;
  arena_t* owner;
  if (!block) {
    return NULL;
  }
  owner = block->owner;
  arena_lock(owner);
  result = block->base;
  arena_unlock(owner);
  return result;
}

ARENA_API size_t arena_block_size(const arena_block_t* block) {
  size_t result;
  arena_t* owner;
  if (!block) {
    return 0;
  }
  owner = block->owner;
  arena_lock(owner);
  result = block->size;
  arena_unlock(owner);
  return result;
}

ARENA_API size_t arena_block_used(const arena_block_t* block) {
  size_t result;
  arena_t* owner;
  if (!block) {
    return 0;
  }
  owner = block->owner;
  arena_lock(owner);
  result = block->used;
  arena_unlock(owner);
  return result;
}

ARENA_API size_t arena_block_committed(const arena_block_t* block) {
  size_t result;
  arena_t* owner;
  if (!block) {
    return 0;
  }
  owner = block->owner;
  arena_lock(owner);
  result = block->committed;
  arena_unlock(owner);
  return result;
}

ARENA_API bool arena_block_is_owned(const arena_block_t* block) {
  bool result;
  arena_t* owner;
  if (!block) {
    return false;
  }
  owner = block->owner;
  arena_lock(owner);
  result = block->owned;
  arena_unlock(owner);
  return result;
}

ARENA_API size_t arena_block_available(const arena_block_t* block) {
  size_t result;
  arena_t* owner;
  if (!block) {
    return 0;
  }
  owner = block->owner;
  arena_lock(owner);
  ARENA_ASSERT(block->used <= block->size);
  result = block->size - block->used;
  arena_unlock(owner);
  return result;
}

ARENA_API bool arena_block_contains(const arena_block_t* block, const void* ptr) {
  bool result;
  arena_t* owner;
  uintptr_t start, value;
  if (!block || !ptr) {
    return false;
  }
  owner = block->owner;
  arena_lock(owner);
  start = (uintptr_t)block->base;
  value = (uintptr_t)ptr;
  result = value >= start && value - start < block->size;
  arena_unlock(owner);
  return result;
}

static size_t arena_sum(const arena_t* arena, arena_sum_kind_t kind) {
  size_t result = 0;
  const arena_block_t* block;
  if (!arena) {
    return 0;
  }
  arena_lock((arena_t*)arena);
  for (block = arena->first; block; block = block->next) {
    ARENA_ASSERT(block->owner == arena);
    ARENA_ASSERT(block->used <= block->size);
    size_t n = kind == ARENA_TOTAL ? block->size : kind == ARENA_USED    ? block->used
                                               : kind == ARENA_AVAILABLE ? block->size - block->used
                                                                         : block->committed;
    if (!arena_add(result, n, &result)) {
      result = SIZE_MAX;
      break;
    }
  }
  arena_unlock((arena_t*)arena);
  return result;
}

ARENA_API bool arena_is_empty(const arena_t* arena) {
  return arena_sum(arena, ARENA_USED) == 0;
}

ARENA_API size_t arena_get_total_size(const arena_t* arena) {
  return arena_sum(arena, ARENA_TOTAL);
}

ARENA_API size_t arena_get_occupied_size(const arena_t* arena) {
  return arena_sum(arena, ARENA_USED);
}

ARENA_API size_t arena_get_available_size(const arena_t* arena) {
  return arena_sum(arena, ARENA_AVAILABLE);
}

ARENA_API size_t arena_get_committed_size(const arena_t* arena) {
  return arena_sum(arena, ARENA_COMMITTED);
}

ARENA_API arena_type_t arena_get_type(const arena_t* arena) {
  if (!arena) {
    return ARENA_DYNAMIC;
  }
  arena_type_t result;
  arena_lock((arena_t*)arena);
  result = arena->type;
  arena_unlock((arena_t*)arena);
  return result;
}

ARENA_API arena_t* arena_get_parent(const arena_t* arena) {
  if (!arena) {
    return NULL;
  }
  arena_t* result;
  arena_lock((arena_t*)arena);
  result = arena->parent;
  arena_unlock((arena_t*)arena);
  return result;
}

ARENA_API const char* arena_get_name(const arena_t* arena) {
  if (!arena) {
    return "";
  }
  const char* result;
  arena_lock((arena_t*)arena);
  result = arena->name;
  arena_unlock((arena_t*)arena);
  return result;
}

ARENA_API void arena_set_name(arena_t* arena, const char* name) {
  if (!arena) {
    return;
  }
  arena_lock(arena);
  arena_name(arena, name);
  arena_unlock(arena);
}

#endif

// =========================================================================================
// END OF FILE
// =========================================================================================

#ifdef __cplusplus
}
#endif

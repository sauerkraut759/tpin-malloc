#include "tpin_malloc.h"

#include <stdio.h>
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <unistd.h>
#include <stdbool.h>
#include <sys/mman.h>

/* ------ ALLOCATOR PARAMETERS ------ */

#define MIN_CAPACITY 32768
#define MAX_CAPACITY 67108864
#define ALIGNMENT 16
#define CHUNK_HEADER_SZ 16
#define MIN_CHUNK_SZ 32
#define SIZE_SZ 8

#define PREV_IN_USE 0x1
#define SBRK_FAILURE ((void *)(-1))

/* ------ UTILS ------ */ 

__always_inline uint64_t max_unsigned(uint64_t a, uint64_t b)
{
	return a > b ? a : b;
}

__always_inline size_t align(size_t bs)
{
	return (bs + (ALIGNMENT-1)) & ~(ALIGNMENT-1);
}

__always_inline bool is_aligned(const void *ptr)
{
	return ((uintptr_t)ptr & (ALIGNMENT-1)) == 0;
}

/* ------ DATA STRUCTS ------ */

struct tpin_chunk {
	size_t prev_size;
	size_t size;
	/*
	 * Flags for size
	 * 0x8 : --
	 * 0x4 : --
	 * 0x2 : --
	 * 0x1 : prev_in_use
	 */
	struct tpin_chunk *next;
	struct tpin_chunk *prev;
};

struct tpin_heap {
	size_t size;
	struct tpin_chunk *top;
	struct tpin_chunk *free;
};

/* ------ CHUNK STRUCT RELATED FUNCTIONS ------*/

__always_inline struct tpin_chunk *chunk_at_offset(struct tpin_chunk *c, size_t offset)
{
	return (struct tpin_chunk *) ((uint8_t *)c + offset);
}

__always_inline void *chunk_to_mem(struct tpin_chunk *c)
{
	return (void *) ((uint8_t *)c + SIZE_SZ*2);
}

__always_inline struct tpin_chunk *mem_to_chunk(void *mem)
{
	return (struct tpin_chunk *) ((uint8_t *)mem - SIZE_SZ*2);
}

__always_inline size_t get_chunk_size(struct tpin_chunk *c)
{
	return (c->size & ~(ALIGNMENT - 1));
}

__always_inline void set_prev_in_use(struct tpin_chunk *c)
{
	c->size |= PREV_IN_USE;
}

__always_inline void set_prev_free(struct tpin_chunk *c)
{
	c->size &= ~PREV_IN_USE;
}

__always_inline size_t get_prev_in_use(struct tpin_chunk *c)
{
	return c->size & PREV_IN_USE;
}

__always_inline size_t is_chunk_in_use(struct tpin_chunk *c)
{
	return get_prev_in_use(chunk_at_offset(c, get_chunk_size(c)));
}

__always_inline size_t get_chunk_flags(struct tpin_chunk *c)
{
	return get_prev_in_use(c);
}

/* ------ HEAP INIT ------ */

// uintptr_t current_brk = 0;

struct tpin_heap _heap= { 0 };
struct tpin_heap *heap= &_heap;

int malloc_init()
{
	void *mem = mmap(NULL, MIN_CAPACITY, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
	if(mem == MAP_FAILED) return 1;

	/*
	void *old_brk = sbrk(MIN_CAPACITY);
	if(old_brk == SBRK_FAILURE) return 1;

	current_brk = (uintptr_t) ((uint8_t *)old_brk + MIN_CAPACITY);
	*/

	heap->size = MIN_CAPACITY;

	//Set initial top
	struct tpin_chunk *top = (struct tpin_chunk *) mem;

	top->size = MIN_CAPACITY;
	top->next = top->prev = NULL;

	heap->top  = top;
	heap->free = NULL;

	return 0;
}

/* ------ ALLOCATION HELPER FUNCTIONS ------ */

/* 
 * Add padding to requested bytes to account for chunk metadata
 * only one SIZE_SZ is added to the padding because prev_size belongs
 * to previous chunk when prev_in_use bit is set to 1.
 */
__always_inline size_t request_to_size(size_t bs)
{
	return max_unsigned(MIN_CHUNK_SZ, align(bs + SIZE_SZ));
}

void free_chunk_remove(struct tpin_chunk *chunk)
{
	if (chunk == heap->free) {
		heap->free = (chunk == chunk->next) ? NULL : chunk->next;
	}
	chunk->prev->next = chunk->next;
	chunk->next->prev = chunk->prev;
}

void free_chunk_insert(struct tpin_chunk *chunk)
{
	chunk->next = (heap->free) ? heap->free : chunk;
	chunk->prev = (heap->free) ? heap->free->prev : chunk;
	if (heap->free) {
		heap->free->prev = chunk;
		chunk->prev->next = chunk;
	}
	heap->free = chunk;
}

struct tpin_chunk *chunk_from_top(size_t sz)
{
	struct tpin_chunk *old_top = heap->top;
	struct tpin_chunk *new_top;
	struct tpin_chunk *new;

	size_t old_size = get_chunk_size(old_top);
	size_t flags = get_chunk_flags(old_top);

	new = old_top;
	new->size = sz;
	new->size |= flags;

	new_top = (struct tpin_chunk *)((uint8_t *)heap->top + sz);
	new_top->size = old_size - sz;
	new_top->next = NULL;
	new_top->prev = new;

	heap->top = new_top;

	return new;
}

struct tpin_chunk *find_free_chunk(size_t sz)
{
	struct tpin_chunk *current = heap->free;
	
	while (current) {
		if (get_chunk_size(current) >= sz) break;
		current = current->next;
		if (current == heap->free) break;
	}
	if (get_chunk_size(current) < sz) return NULL;

	free_chunk_remove(current);

	return current;
}

void *tpin_malloc(size_t req)
{
	// check for overflow
	assert(req + SIZE_SZ > req);
	if (req + SIZE_SZ < req) return NULL;

	size_t sz = request_to_size(req);
	struct tpin_chunk *chunk = NULL; // valid chunk for request

	assert(sz < MAX_CAPACITY && sz + heap->size < MAX_CAPACITY);
	if (sz > MAX_CAPACITY || sz + heap->size > MAX_CAPACITY) return NULL;

	if (heap->size == 0) {
		int error = malloc_init();
		if (error) return NULL;
	}

	//check for a suitable free chunk
	if (heap->free) {
		chunk = find_free_chunk(sz);
	}

	if (!chunk) {

		if (sz + MIN_CHUNK_SZ > get_chunk_size(heap->top)) {
			// TODO: IMPLEMENT EXPAND HEAP
			printf("Not enough memory left, heap expansion not implemented");
			return NULL;
		}
		// do top split
		chunk = chunk_from_top(sz);
	}

	assert(chunk);
	
	set_prev_in_use(chunk_at_offset(chunk, get_chunk_size(chunk)));

	return chunk_to_mem(chunk);
}

void tpin_free(void *mem)
{
	// NULL pointer check
	if (!mem) return;
	// Alignment check
	if (!is_aligned(mem)) return;

	struct tpin_chunk *chunk = mem_to_chunk(mem);
	struct tpin_chunk *next;
	struct tpin_chunk *prev;
	struct tpin_chunk *next_after; //next chunk after coalescing

	// TODO: Check if mem belongs to the heap
	// Double free check
	if (!is_chunk_in_use(chunk)) return;

	size_t size = get_chunk_size(chunk);
	size_t flags = get_chunk_flags(chunk);

	bool coalesced_back = false;
	
	next = chunk_at_offset(chunk, size);

	/* forward coalescing */
	if (next != heap->top && !is_chunk_in_use(next)) {
		size += get_chunk_size(next);
		free_chunk_remove(next);
	}
	
	/* backwards coalescing */
	if (!get_prev_in_use(chunk)) {
		prev = (struct tpin_chunk *) ((uint8_t *)chunk - chunk->prev_size);
		size += get_chunk_size(prev);

		flags |= prev->size & PREV_IN_USE;

		chunk = prev;
		coalesced_back = true;
	}

	chunk->size = size | flags;

	/* update next chunk flags after coalescing */
	next_after = chunk_at_offset(chunk, size);
	set_prev_free(next_after);
	next_after->prev_size = size;

	/* Previous chunk was already on the list */
	if (!coalesced_back) free_chunk_insert(chunk);
}


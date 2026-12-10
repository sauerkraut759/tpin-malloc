#ifndef TPIN_MALLOC_H
#define TPIN_MALLOC_H

#include <stdint.h>
#include <stddef.h>

#ifndef __always_inline
#define __always_inline inline __attribute__((always_inline))
#endif

void *tpin_malloc(size_t);
void tpin_free(void *);

#endif


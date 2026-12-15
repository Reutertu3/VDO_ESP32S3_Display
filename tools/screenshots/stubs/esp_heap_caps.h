/* PC stub for the screenshot tool. */
#pragma once
#include <assert.h>
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM 0
#define heap_caps_malloc(size, caps) malloc(size)
#define MALLOC_CAP_INTERNAL 1
/* Typical values of the board. */
#define heap_caps_get_free_size(caps) ((caps) == MALLOC_CAP_INTERNAL ? 241u * 1024u : 5523u * 1024u)

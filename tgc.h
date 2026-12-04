#ifndef TGC_H
#define TGC_H

#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <setjmp.h>

typedef struct {
    void *ptr;
    size_t size, hash;
} tgc_ptr_t;

typedef struct {
    void *bottom;
    uintptr_t minptr, maxptr;
    tgc_ptr_t *items, *frees;
    size_t nitems, nslots, mitems, nfrees;
    double loadfactor, sweepfactor;
} tgc_t;

void  tgc_start(tgc_t *gc, void *stk);
void  tgc_stop(tgc_t *gc);

void *tgc_malloc(tgc_t *gc, size_t size);
void *tgc_calloc(tgc_t *gc, size_t count, size_t size);
void *tgc_realloc(tgc_t *gc, void *ptr, size_t size);

#endif


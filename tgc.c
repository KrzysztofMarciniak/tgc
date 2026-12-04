#include "tgc.h"

static size_t tgc_hash(void *ptr) {
    uintptr_t p = (uintptr_t)ptr;
    return (size_t)((13 * p) ^ (p >> 15));
}

static size_t tgc_probe(tgc_t *gc, size_t i, size_t h) {
    return (i + gc->nslots - (h - 1)) % gc->nslots;
}

static size_t tgc_ideal_size(tgc_t *gc, size_t size) {
    static const size_t primes[] = {
        5, 11, 23, 53, 101, 197, 389, 683,
        1259, 2417, 4733, 9371, 18617, 37097,
        74093, 148073, 296099, 592019,
        1100009, 2200013, 4400021, 8800019
    };

    size_t i;
    size = (size_t)((double)(size + 1) / gc->loadfactor);

    for (i = 0; i < sizeof(primes) / sizeof(primes[0]); i++) {
        if (primes[i] >= size) return primes[i];
    }

    return size;
}

static tgc_ptr_t *tgc_get_ptr(tgc_t *gc, void *ptr) {
    size_t i, j, h;

    if (!gc->nslots) return NULL;

    i = tgc_hash(ptr) % gc->nslots;
    j = 0;

    while (1) {
        h = gc->items[i].hash;

        if (!h || j > tgc_probe(gc, i, h)) return NULL;
        if (gc->items[i].ptr == ptr) return &gc->items[i];

        i = (i + 1) % gc->nslots;
        j++;
    }
}

static void tgc_add_ptr(tgc_t *gc, void *ptr, size_t size) {
    tgc_ptr_t item, tmp;
    size_t i, j, h, p;

    i = tgc_hash(ptr) % gc->nslots;
    j = 0;

    item.ptr = ptr;
    item.size = size;
    item.hash = i + 1;

    while (1) {
        h = gc->items[i].hash;

        if (!h) {
            gc->items[i] = item;
            return;
        }

        if (gc->items[i].ptr == ptr) return;

        p = tgc_probe(gc, i, h);

        if (j >= p) {
            tmp = gc->items[i];
            gc->items[i] = item;
            item = tmp;
            j = p;
        }

        i = (i + 1) % gc->nslots;
        j++;
    }
}

static void tgc_rem_ptr(tgc_t *gc, void *ptr) {
    size_t i, j, h, next;

    if (!gc->nitems || !gc->nslots) return;

    i = tgc_hash(ptr) % gc->nslots;
    j = 0;

    while (1) {
        h = gc->items[i].hash;

        if (!h || j > tgc_probe(gc, i, h)) return;

        if (gc->items[i].ptr == ptr) {
            memset(&gc->items[i], 0, sizeof(tgc_ptr_t));

            while (1) {
                next = (i + 1) % gc->nslots;
                h = gc->items[next].hash;

                if (!h || tgc_probe(gc, next, h) == 0) break;

                gc->items[i] = gc->items[next];
                memset(&gc->items[next], 0, sizeof(tgc_ptr_t));
                i = next;
            }

            gc->nitems--;
            return;
        }

        i = (i + 1) % gc->nslots;
        j++;
    }
}

static int tgc_rehash(tgc_t *gc, size_t size) {
    size_t i;
    tgc_ptr_t *old = gc->items;
    size_t old_size = gc->nslots;

    tgc_ptr_t *items = calloc(size, sizeof(tgc_ptr_t));
    if (!items) return 0;

    gc->items = items;
    gc->nslots = size;

    for (i = 0; i < old_size; i++) {
        if (old[i].hash) {
            tgc_add_ptr(gc, old[i].ptr, old[i].size);
        }
    }

    free(old);
    return 1;
}

static int tgc_resize(tgc_t *gc) {
    size_t size = tgc_ideal_size(gc, gc->nitems);

    if (size == gc->nslots) return 1;
    return tgc_rehash(gc, size);
}

static void tgc_mark_ptr(tgc_t *gc, void *ptr) {
    tgc_ptr_t *item;
    size_t i;

    uintptr_t p = (uintptr_t)ptr;

    if (p < gc->minptr || p > gc->maxptr) return;

    item = tgc_get_ptr(gc, ptr);
    if (!item) return;

    if (item->hash == 0) return;

    /* Marking uses the high bit of the hash field. */
    if (item->hash & ((size_t)1 << (sizeof(size_t) * 8 - 1))) return;

    item->hash |= (size_t)1 << (sizeof(size_t) * 8 - 1);

    for (i = 0; i < item->size / sizeof(void *); i++) {
        tgc_mark_ptr(gc, ((void **)item->ptr)[i]);
    }
}

static void tgc_mark(tgc_t *gc) {
    jmp_buf env;
    void *stack;
    uintptr_t p, bottom, top;

    if (!gc->nitems) return;

    memset(&env, 0, sizeof(env));
    setjmp(env);

    bottom = (uintptr_t)gc->bottom;
    top = (uintptr_t)&stack;

    if (bottom < top) {
        for (p = top; p >= bottom; p -= sizeof(void *)) {
            tgc_mark_ptr(gc, *(void **)p);
            if (p < bottom + sizeof(void *)) break;
        }
    } else {
        for (p = top; p <= bottom; p += sizeof(void *)) {
            tgc_mark_ptr(gc, *(void **)p);
            if (p > bottom - sizeof(void *)) break;
        }
    }
}

static void tgc_sweep(tgc_t *gc) {
    size_t i, j, next, h;

    for (i = 0; i < gc->nslots; i++) {
        if (!gc->items[i].hash) continue;

        if (gc->items[i].hash & ((size_t)1 << (sizeof(size_t) * 8 - 1))) {
            gc->items[i].hash &= ~((size_t)1 << (sizeof(size_t) * 8 - 1));
            continue;
        }

        free(gc->items[i].ptr);
        gc->items[i].ptr = NULL;
        gc->items[i].size = 0;
        gc->items[i].hash = 0;
        gc->nitems--;

        j = i;

        while (1) {
            next = (j + 1) % gc->nslots;
            h = gc->items[next].hash;

            if (!h || tgc_probe(gc, next, h) == 0) break;

            gc->items[j] = gc->items[next];
            memset(&gc->items[next], 0, sizeof(tgc_ptr_t));
            j = next;
        }
    }

    tgc_resize(gc);
    gc->mitems = gc->nitems + gc->nitems / 2 + 1;
}

static void *tgc_add(tgc_t *gc, void *ptr, size_t size) {
    uintptr_t p = (uintptr_t)ptr;

    gc->nitems++;

    if (p < gc->minptr) gc->minptr = p;
    if (p + size > gc->maxptr) gc->maxptr = p + size;

    if (!tgc_resize(gc)) {
        gc->nitems--;
        free(ptr);
        return NULL;
    }

    tgc_add_ptr(gc, ptr, size);

    if (gc->nitems > gc->mitems) {
        tgc_mark(gc);
        tgc_sweep(gc);
    }

    return ptr;
}

void tgc_start(tgc_t *gc, void *stk) {
    memset(gc, 0, sizeof(*gc));

    gc->bottom = stk;
    gc->minptr = UINTPTR_MAX;
    gc->loadfactor = 0.9;
    gc->sweepfactor = 0.5;
    gc->mitems = 16;
}

void tgc_stop(tgc_t *gc) {
    size_t i;

    for (i = 0; i < gc->nslots; i++) {
        if (gc->items[i].hash) {
            free(gc->items[i].ptr);
        }
    }

    free(gc->items);
    free(gc->frees);

    memset(gc, 0, sizeof(*gc));
}

void *tgc_malloc(tgc_t *gc, size_t size) {
    void *ptr = malloc(size);

    if (!ptr) return NULL;
    return tgc_add(gc, ptr, size);
}

void *tgc_calloc(tgc_t *gc, size_t count, size_t size) {
    void *ptr;

    if (size && count > SIZE_MAX / size) return NULL;

    ptr = calloc(count, size);
    if (!ptr) return NULL;

    return tgc_add(gc, ptr, count * size);
}

void *tgc_realloc(tgc_t *gc, void *ptr, size_t size) {
    tgc_ptr_t *item;
    void *new_ptr;

    if (!ptr) return tgc_malloc(gc, size);

    item = tgc_get_ptr(gc, ptr);
    if (!item) return NULL;

    if (!size) {
        tgc_rem_ptr(gc, ptr);
        free(ptr);
        return NULL;
    }

    /* Remove before realloc so a moved allocation can be reinserted. */
    tgc_rem_ptr(gc, ptr);

    new_ptr = realloc(ptr, size);

    if (!new_ptr) {
        tgc_add_ptr(gc, ptr, item->size);
        gc->nitems++;
        return NULL;
    }

    return tgc_add(gc, new_ptr, size);
}

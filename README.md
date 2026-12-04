# Tiny Garbage Collector

A tiny conservative mark-and-sweep garbage collector for C.

## Features

- Automatic memory management
- Conservative stack scanning
- Tracks allocations made through `tgc_malloc`, `tgc_calloc`, and `tgc_realloc`
- No manual `free()` required
- Small API with no external dependencies

## Usage

Include `tgc.h` and link `tgc.c` into your project.

```c
#include "tgc.h"
#include <stdio.h>
#include <string.h>

static tgc_t gc;

void example(void) {
    char *message = tgc_malloc(&gc, 64);
    strcpy(message, "Hello, garbage collector!");

    printf("%s\n", message);
}

int main(void) {
    int stack;

    tgc_start(&gc, &stack);

    example();

    tgc_stop(&gc);
    return 0;
}
```

## API

### `tgc_start`

```c
void tgc_start(tgc_t *gc, void *stack);
```

Initialize the garbage collector. Pass the address of a local variable in your `main` function as the stack boundary.

### `tgc_stop`

```c
void tgc_stop(tgc_t *gc);
```

Stop the collector and free all remaining allocations.

### `tgc_malloc`

```c
void *tgc_malloc(tgc_t *gc, size_t size);
```

Allocate memory. The allocation is automatically freed when it becomes unreachable.

### `tgc_calloc`

```c
void *tgc_calloc(tgc_t *gc, size_t count, size_t size);
```

Allocate zero-initialized memory.

### `tgc_realloc`

```c
void *tgc_realloc(tgc_t *gc, void *ptr, size_t size);
```

Resize an existing allocation while keeping it tracked. Passing `NULL` behaves like `tgc_malloc`.

## Examples

### Dynamic arrays

```c
int *numbers = tgc_malloc(&gc, 10 * sizeof(int));

for (int i = 0; i < 10; i++) {
    numbers[i] = i;
}

/* Grow the array */
numbers = tgc_realloc(&gc, numbers, 20 * sizeof(int));
```

### Linked lists

```c
typedef struct Node {
    int value;
    struct Node *next;
} Node;

Node *create_list(int count) {
    Node *head = NULL;

    for (int i = 0; i < count; i++) {
        Node *node = tgc_malloc(&gc, sizeof(Node));

        node->value = i;
        node->next = head;
        head = node;
    }

    return head;
}
```

When the list is no longer reachable, its nodes can be collected automatically.

### Nested allocations

```c
typedef struct {
    char *name;
    char *description;
} Person;

Person *person = tgc_calloc(&gc, 1, sizeof(Person));

person->name = tgc_malloc(&gc, 32);
person->description = tgc_malloc(&gc, 128);

strcpy(person->name, "Alice");
strcpy(person->description, "Example user");
```

The collector scans allocations recursively, so the strings remain reachable while the `Person` allocation is reachable.

## How It Works

`tgc` uses conservative mark-and-sweep garbage collection:

1. Every allocation is registered internally.
2. The collector scans the stack for pointers to tracked allocations.
3. It recursively scans reachable allocations for more pointers.
4. Allocations that cannot be reached are freed.

Collection happens automatically when the number of allocations exceeds an internal threshold.

## Limitations

Because this is a conservative garbage collector, there are a few important restrictions:

- Pointers must point to the beginning of an allocation. Interior pointers are not recognized.
- Pointers stored only in global or static variables are not considered roots.
- Pointers stored in memory allocated outside `tgc` are not scanned.
- Allocations referenced only by another thread are not protected.
- Arbitrary data that happens to look like a pointer may keep an allocation alive.
- Compiler optimizations, register allocation, and stack layout can affect conservative stack scanning.

This library relies on implementation-specific assumptions about C memory and stack behavior. It is not strictly portable or guaranteed safe by the C standard.

## License

See `LICENSE`.

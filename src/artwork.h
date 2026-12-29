#ifndef ARTWORK_H
#define ARTWORK_H

#include <stddef.h>

typedef struct
{
    unsigned char *data;
    size_t size;
} artwork_t;

void artwork_clear(artwork_t *artwork);
int artwork_load(const char *path, artwork_t *artwork);

#endif

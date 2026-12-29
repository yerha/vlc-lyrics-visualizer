#ifndef COVER_H
#define COVER_H

#include <CoreGraphics/CoreGraphics.h>
#include <stddef.h>

int CoverImagesCreate(const unsigned char *data, size_t size,
                      CGImageRef *cover, CGImageRef *background);

#endif

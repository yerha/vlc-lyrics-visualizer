#ifndef RENDER_H
#define RENDER_H

#include <CoreGraphics/CoreGraphics.h>
#include "lyrics.h"

void RenderLyricsFrame(CGContextRef context, int width, int height,
                       double position, double duration,
                       const lyric_doc_t *doc, const char *message);

#endif

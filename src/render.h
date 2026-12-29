#ifndef RENDER_H
#define RENDER_H

#include <CoreGraphics/CoreGraphics.h>
#include "lyrics.h"

typedef struct
{
    const char *title;
    const char *artist;
    const char *album;
    CGImageRef cover;
    CGImageRef background;
} render_track_t;

void RenderLyricsFrame(CGContextRef context, int width, int height,
                       double position, double duration,
                       const lyric_doc_t *doc, const render_track_t *track,
                       const char *message);

#endif

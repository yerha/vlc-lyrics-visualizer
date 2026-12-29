#include "render.h"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreText/CoreText.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FONT_BOLD CFSTR("PingFangSC-Semibold")
#define FONT_REGULAR CFSTR("PingFangSC-Regular")

static CFAttributedStringRef CreateAttributedString(const char *text,
                                                    CTFontRef font,
                                                    CGFloat alpha)
{
    CFStringRef string = CFStringCreateWithCString(
        kCFAllocatorDefault, text, kCFStringEncodingUTF8);
    if (string == NULL)
        return NULL;
    CGColorRef color = CGColorCreateGenericRGB(1.0, 1.0, 1.0, alpha);
    CFTypeRef keys[] = { kCTFontAttributeName, kCTForegroundColorAttributeName };
    CFTypeRef values[] = { font, color };
    CFDictionaryRef attributes = CFDictionaryCreate(
        kCFAllocatorDefault, (const void **)keys, (const void **)values, 2,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef attributed = CFAttributedStringCreate(
        kCFAllocatorDefault, string, attributes);
    CFRelease(attributes);
    CFRelease(color);
    CFRelease(string);
    return attributed;
}

static CTLineRef CreateLine(const char *text, CTFontRef font, CGFloat alpha)
{
    CFAttributedStringRef attributed = CreateAttributedString(text, font, alpha);
    if (attributed == NULL)
        return NULL;
    CTLineRef line = CTLineCreateWithAttributedString(attributed);
    CFRelease(attributed);
    return line;
}

static CTLineRef CreateFittedLine(const char *text, double maximum_width,
                                  double preferred, double minimum,
                                  CFStringRef font_name, CGFloat alpha)
{
    if (text == NULL || text[0] == '\0')
        return NULL;
    for (double current = preferred; current >= minimum; current -= 2.0)
    {
        CTFontRef font = CTFontCreateWithName(font_name, current, NULL);
        CTLineRef line = CreateLine(text, font, alpha);
        CFRelease(font);
        if (line == NULL)
            return NULL;
        CGFloat ascent = 0;
        CGFloat descent = 0;
        CGFloat leading = 0;
        double line_width = CTLineGetTypographicBounds(
            line, &ascent, &descent, &leading);
        if (line_width <= maximum_width)
            return line;
        CFRelease(line);
    }
    CTFontRef font = CTFontCreateWithName(font_name, minimum, NULL);
    CTLineRef line = CreateLine(text, font, alpha);
    CGFloat ascent = 0;
    CGFloat descent = 0;
    CGFloat leading = 0;
    double line_width = CTLineGetTypographicBounds(
        line, &ascent, &descent, &leading);
    if (line_width > maximum_width)
    {
        CTLineRef ellipsis = CreateLine("…", font, alpha);
        CTLineRef truncated = CTLineCreateTruncatedLine(
            line, maximum_width, kCTLineTruncationEnd, ellipsis);
        CFRelease(ellipsis);
        CFRelease(line);
        line = truncated;
    }
    CFRelease(font);
    return line;
}

static int CreateWrappedTitle(const char *text, double maximum_width,
                              double preferred, double minimum, CGFloat alpha,
                              CTLineRef lines[2], double *used_size)
{
    if (text == NULL || text[0] == '\0')
        return 0;
    CFStringRef string = CFStringCreateWithCString(
        kCFAllocatorDefault, text, kCFStringEncodingUTF8);
    if (string == NULL)
        return 0;
    CFIndex total_length = CFStringGetLength(string);
    for (double size = preferred; size >= minimum; size -= 1.0)
    {
        CTFontRef font = CTFontCreateWithName(FONT_BOLD, size, NULL);
        CFAttributedStringRef attributed = CreateAttributedString(text, font, alpha);
        CTTypesetterRef typesetter = CTTypesetterCreateWithAttributedString(attributed);
        CFIndex first_length = CTTypesetterSuggestLineBreak(
            typesetter, 0, maximum_width);
        bool fits = false;
        if (first_length >= total_length)
        {
            lines[0] = CTTypesetterCreateLine(
                typesetter, CFRangeMake(0, total_length));
            lines[1] = NULL;
            fits = true;
        }
        else if (first_length > 0)
        {
            CFIndex remaining = total_length - first_length;
            CFIndex second_length = CTTypesetterSuggestLineBreak(
                typesetter, first_length, maximum_width);
            if (second_length >= remaining)
            {
                lines[0] = CTTypesetterCreateLine(
                    typesetter, CFRangeMake(0, first_length));
                lines[1] = CTTypesetterCreateLine(
                    typesetter, CFRangeMake(first_length, second_length));
                fits = true;
            }
        }
        CFRelease(typesetter);
        CFRelease(attributed);
        CFRelease(font);
        if (fits)
        {
            *used_size = size;
            CFRelease(string);
            return lines[1] == NULL ? 1 : 2;
        }
    }

    CTFontRef font = CTFontCreateWithName(FONT_BOLD, minimum, NULL);
    CFAttributedStringRef attributed = CreateAttributedString(text, font, alpha);
    CTLineRef full_line = CTLineCreateWithAttributedString(attributed);
    CGFloat ascent = 0;
    CGFloat descent = 0;
    CGFloat leading = 0;
    double full_width = CTLineGetTypographicBounds(
        full_line, &ascent, &descent, &leading);
    if (full_width > maximum_width)
    {
        CTLineRef ellipsis = CreateLine("…", font, alpha);
        lines[0] = CTLineCreateTruncatedLine(
            full_line, maximum_width, kCTLineTruncationEnd, ellipsis);
        CFRelease(ellipsis);
        CFRelease(full_line);
    }
    else
        lines[0] = full_line;
    lines[1] = NULL;
    CFRelease(attributed);
    CFRelease(font);
    CFRelease(string);
    *used_size = minimum;
    return 1;
}

static void DrawLineAt(CGContextRef context, CTLineRef line, double x,
                       double center_y, CGFloat alpha)
{
    CGFloat ascent = 0;
    CGFloat descent = 0;
    CGFloat leading = 0;
    CTLineGetTypographicBounds(line, &ascent, &descent, &leading);
    CGContextSetTextPosition(context, x, center_y - (ascent - descent) / 2.0);
    CGContextSetAlpha(context, alpha);
    CTLineDraw(line, context);
    CGContextSetAlpha(context, 1.0);
}

static void FillRoundedRect(CGContextRef context, CGRect rect, CGFloat radius)
{
    CGPathRef path = CGPathCreateWithRoundedRect(rect, radius, radius, NULL);
    CGContextAddPath(context, path);
    CGContextFillPath(context);
    CGPathRelease(path);
}

static void DrawAspectFill(CGContextRef context, CGImageRef image, CGRect target)
{
    double image_width = (double)CGImageGetWidth(image);
    double image_height = (double)CGImageGetHeight(image);
    if (image_width <= 0 || image_height <= 0)
        return;
    double scale = fmax(target.size.width / image_width,
                        target.size.height / image_height);
    double draw_width = image_width * scale;
    double draw_height = image_height * scale;
    CGRect destination = CGRectMake(
        target.origin.x + (target.size.width - draw_width) / 2.0,
        target.origin.y + (target.size.height - draw_height) / 2.0,
        draw_width, draw_height);
    CGContextDrawImage(context, destination, image);
}

static void DrawCover(CGContextRef context, CGRect rect, CGImageRef image)
{
    CGPathRef path = CGPathCreateWithRoundedRect(rect, 22, 22, NULL);

    CGContextSaveGState(context);
    CGColorRef shadow = CGColorCreateGenericRGB(0.0, 0.0, 0.0, 0.42);
    CGContextSetShadowWithColor(context, CGSizeMake(0, -18), 36, shadow);
    CGColorRelease(shadow);
    CGContextSetRGBFillColor(context, 0.08, 0.09, 0.13, 0.9);
    CGContextAddPath(context, path);
    CGContextFillPath(context);
    CGContextRestoreGState(context);

    CGContextSaveGState(context);
    CGContextAddPath(context, path);
    CGContextClip(context);
    if (image != NULL)
        DrawAspectFill(context, image, rect);
    else
    {
        CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
        CGFloat locations[] = { 0.0, 1.0 };
        CGFloat colors[] = {
            0.07, 0.12, 0.19, 1.0,
            0.17, 0.24, 0.36, 1.0
        };
        CGGradientRef gradient = CGGradientCreateWithColorComponents(
            space, colors, locations, 2);
        CGContextDrawLinearGradient(context, gradient,
            CGPointMake(rect.origin.x, rect.origin.y),
            CGPointMake(rect.origin.x + rect.size.width,
                        rect.origin.y + rect.size.height), 0);
        CGGradientRelease(gradient);
        CGColorSpaceRelease(space);
    }
    CGContextRestoreGState(context);

    CGContextSaveGState(context);
    CGContextAddPath(context, path);
    CGContextSetRGBStrokeColor(context, 1.0, 1.0, 1.0, 0.12);
    CGContextSetLineWidth(context, 1.0);
    CGContextStrokePath(context);
    CGContextRestoreGState(context);
    CGPathRelease(path);
}

static void DrawBackground(CGContextRef context, int width, int height,
                           const render_track_t *track)
{
    if (track != NULL && track->background != NULL)
    {
        CGContextSaveGState(context);
        CGContextSetInterpolationQuality(context, kCGInterpolationHigh);
        CGContextDrawImage(context, CGRectMake(0, 0, width, height),
                           track->background);
        CGContextRestoreGState(context);
    }
    else
    {
        CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
        CGFloat locations[] = { 0.0, 1.0 };
        CGFloat colors[] = {
            0.022, 0.030, 0.070, 1.0,
            0.045, 0.055, 0.105, 1.0
        };
        CGGradientRef background = CGGradientCreateWithColorComponents(
            space, colors, locations, 2);
        CGContextDrawLinearGradient(context, background,
            CGPointMake(0, 0), CGPointMake(0, height), 0);
        CGGradientRelease(background);
        CGColorSpaceRelease(space);
    }

    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGFloat shade_locations[] = { 0.0, 0.52, 1.0 };
    CGFloat shade_colors[] = {
        0.012, 0.016, 0.030, 0.78,
        0.012, 0.016, 0.030, 0.46,
        0.012, 0.016, 0.030, 0.27
    };
    CGGradientRef shade = CGGradientCreateWithColorComponents(
        space, shade_colors, shade_locations, 3);
    CGContextDrawLinearGradient(context, shade,
        CGPointMake(0, 0), CGPointMake(0, height), 0);
    CGGradientRelease(shade);

    CGFloat side_locations[] = { 0.0, 1.0 };
    CGFloat side_colors[] = {
        0.012, 0.016, 0.030, 0.30,
        0.012, 0.016, 0.030, 0.0
    };
    CGGradientRef side_shade = CGGradientCreateWithColorComponents(
        space, side_colors, side_locations, 2);
    CGContextDrawLinearGradient(context, side_shade,
        CGPointMake(0, 0), CGPointMake(width * 0.56, 0), 0);
    CGGradientRelease(side_shade);
    CGColorSpaceRelease(space);
}

static void DrawTime(CGContextRef context, const char *text, double center_y,
                     double x, double right_edge, bool align_right)
{
    CTFontRef font = CTFontCreateWithName(FONT_REGULAR, 16, NULL);
    CTLineRef line = CreateLine(text, font, 0.52);
    CFRelease(font);
    if (line == NULL)
        return;
    if (align_right)
    {
        CGFloat ascent = 0;
        CGFloat descent = 0;
        CGFloat leading = 0;
        double text_width = CTLineGetTypographicBounds(
            line, &ascent, &descent, &leading);
        x = right_edge - text_width;
    }
    DrawLineAt(context, line, x, center_y, 1.0);
    CFRelease(line);
}

static void DrawTrackColumn(CGContextRef context, int width, int height,
                            const render_track_t *track,
                            double position, double duration)
{
    const double left = 64.0;
    const double cover_size = 316.0;
    const CGRect cover = CGRectMake(left, height - 108.0 - cover_size,
                                    cover_size, cover_size);

    CTFontRef brand_font = CTFontCreateWithName(FONT_BOLD, 18, NULL);
    CTLineRef brand = CreateLine("NOW PLAYING", brand_font, 0.42);
    CFRelease(brand_font);
    if (brand != NULL)
    {
        DrawLineAt(context, brand, left, height - 62.0, 1.0);
        CFRelease(brand);
    }

    DrawCover(context, cover, track != NULL ? track->cover : NULL);

    const char *title = track != NULL ? track->title : NULL;
    const char *artist = track != NULL ? track->artist : NULL;
    const char *album = track != NULL ? track->album : NULL;
    CTLineRef title_lines[2] = { NULL, NULL };
    double title_size = 0;
    int title_count = CreateWrappedTitle(title, cover_size, 29, 16, 0.96,
                                         title_lines, &title_size);
    double title_center = height - 467.0;
    double details_shift = 0;
    double title_spacing = title_size + 4.0;
    if (title_count == 2)
    {
        title_center += title_spacing / 2.0;
        details_shift = title_spacing;
    }
    for (int i = 0; i < title_count; i++)
    {
        if (title_lines[i] == NULL)
            continue;
        DrawLineAt(context, title_lines[i], left,
                   title_center - title_spacing * i, 1.0);
        CFRelease(title_lines[i]);
    }
    CTLineRef line = CreateFittedLine(artist, cover_size, 20, 12,
                                      FONT_REGULAR, 0.64);
    if (line != NULL)
    {
        DrawLineAt(context, line, left,
                   height - 507.0 - details_shift, 1.0);
        CFRelease(line);
    }
    if (album != NULL && title != NULL && strcmp(album, title) != 0)
    {
        line = CreateFittedLine(album, cover_size, 17, 11,
                                FONT_REGULAR, 0.40);
        if (line != NULL)
        {
            DrawLineAt(context, line, left,
                       height - 538.0 - details_shift, 1.0);
            CFRelease(line);
        }
    }

    if (duration > 0)
    {
        double progress = position / duration;
        if (progress < 0)
            progress = 0;
        if (progress > 1)
            progress = 1;
        const double bar_y = height - 608.0;
        CGContextSetRGBFillColor(context, 1.0, 1.0, 1.0, 0.18);
        FillRoundedRect(context, CGRectMake(left, bar_y, cover_size, 4.0), 2.0);
        if (progress > 0)
        {
            CGContextSetRGBFillColor(context, 1.0, 1.0, 1.0, 0.93);
            FillRoundedRect(context,
                CGRectMake(left, bar_y, fmax(4.0, cover_size * progress), 4.0),
                2.0);
        }
        char current_time[32];
        char total_time[32];
        int now = position > 0 ? (int)position : 0;
        int total = (int)duration;
        snprintf(current_time, sizeof(current_time), "%02d:%02d",
                 now / 60, now % 60);
        snprintf(total_time, sizeof(total_time), "%02d:%02d",
                 total / 60, total % 60);
        DrawTime(context, current_time, height - 640.0, left,
                 left + cover_size, false);
        DrawTime(context, total_time, height - 640.0, left,
                 left + cover_size, true);
    }
    (void)width;
}

typedef struct
{
    double offset;
    double size;
    double minimum;
    double alpha;
} lyric_slot_t;

static lyric_slot_t LyricSlot(double delta)
{
    static const lyric_slot_t slots[] = {
        { 226.0, 22.0, 14.0, 0.00 },
        { 170.0, 25.0, 15.0, 0.18 },
        { 89.0, 31.0, 17.0, 0.33 },
        { 0.0, 43.0, 24.0, 1.00 },
        { -84.0, 31.0, 17.0, 0.54 },
        { -145.0, 27.0, 15.0, 0.32 },
        { -196.0, 23.0, 14.0, 0.17 },
        { -238.0, 21.0, 13.0, 0.10 },
        { -280.0, 19.0, 12.0, 0.07 },
        { -326.0, 17.0, 11.0, 0.05 },
        { -366.0, 15.0, 10.0, 0.00 }
    };
    double position = delta + 3.0;
    if (position <= 0.0)
        return slots[0];
    if (position >= 10.0)
        return slots[10];
    int low = (int)floor(position);
    double fraction = position - low;
    lyric_slot_t result = {
        slots[low].offset + (slots[low + 1].offset - slots[low].offset) * fraction,
        slots[low].size + (slots[low + 1].size - slots[low].size) * fraction,
        slots[low].minimum + (slots[low + 1].minimum - slots[low].minimum) * fraction,
        slots[low].alpha + (slots[low + 1].alpha - slots[low].alpha) * fraction
    };
    return result;
}

static void DrawLyrics(CGContextRef context, int width, int height,
                       double position, const lyric_doc_t *doc)
{
    const double left = 464.0;
    const double right = width - 64.0;
    const double maximum_width = right - left;
    const double center_y = height - 297.0;
    long current = lyric_doc_index_at(doc, position);

    if (current < 0)
    {
        for (long index = 0; index <= 6 && (size_t)index < doc->count; index++)
        {
            const char *text = doc->lines[index].text;
            if (text[0] == '\0')
                continue;
            lyric_slot_t slot = index == 0
                ? (lyric_slot_t){ 0.0, 38.0, 18.0, 0.50 }
                : LyricSlot((double)index);
            if (slot.alpha < 0.002)
                continue;
            CTLineRef line = CreateFittedLine(text, maximum_width,
                                              slot.size, slot.minimum,
                                              FONT_REGULAR, slot.alpha);
            if (line == NULL)
                continue;
            DrawLineAt(context, line, left, center_y + slot.offset, 1.0);
            CFRelease(line);
        }
        return;
    }

    for (long delta = -2; delta <= 6; delta++)
    {
        long index = current + delta;
        if (index < 0 || (size_t)index >= doc->count)
            continue;
        const char *text = doc->lines[index].text;
        if (text[0] == '\0')
            continue;
        lyric_slot_t slot = LyricSlot((double)delta);
        if (slot.alpha < 0.002)
            continue;
        CFStringRef font_name = delta == 0 ? FONT_BOLD : FONT_REGULAR;
        CTLineRef line = CreateFittedLine(text, maximum_width,
                                          slot.size, slot.minimum,
                                          font_name, slot.alpha);
        if (line == NULL)
            continue;
        DrawLineAt(context, line, left, center_y + slot.offset, 1.0);
        CFRelease(line);
    }
}

static void DrawStatus(CGContextRef context, int width, int height,
                       const char *message)
{
    if (message == NULL)
        return;
    const double left = 464.0;
    const double right = width - 64.0;
    CTLineRef line = CreateFittedLine(message, right - left, 30, 18,
                                      FONT_REGULAR, 0.62);
    if (line == NULL)
        return;
    CGFloat ascent = 0;
    CGFloat descent = 0;
    CGFloat leading = 0;
    double text_width = CTLineGetTypographicBounds(
        line, &ascent, &descent, &leading);
    DrawLineAt(context, line, left + (right - left - text_width) / 2.0,
               height * 0.42, 1.0);
    CFRelease(line);
}

void RenderLyricsFrame(CGContextRef context, int width, int height,
                       double position, double duration,
                       const lyric_doc_t *doc, const render_track_t *track,
                       const char *message)
{
    DrawBackground(context, width, height, track);
    DrawTrackColumn(context, width, height, track, position, duration);
    if (doc != NULL && doc->count > 0)
        DrawLyrics(context, width, height, position, doc);
    else
        DrawStatus(context, width, height, message);
}

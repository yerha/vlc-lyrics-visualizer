#include "render.h"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreText/CoreText.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FONT_BOLD CFSTR("PingFangSC-Semibold")
#define FONT_REGULAR CFSTR("PingFangSC-Regular")

static CTLineRef CreateLine(const char *text, CTFontRef font, CGFloat alpha)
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
    CTLineRef line = CTLineCreateWithAttributedString(attributed);
    CFRelease(attributed);
    CFRelease(attributes);
    CFRelease(color);
    CFRelease(string);
    return line;
}

static void DrawCenteredLine(CGContextRef context, double width, double center_y,
                             CTLineRef line, CGFloat alpha)
{
    CGFloat ascent = 0;
    CGFloat descent = 0;
    CGFloat leading = 0;
    double text_width = CTLineGetTypographicBounds(line, &ascent, &descent, &leading);
    CGContextSetTextPosition(context,
        (width - text_width) / 2.0,
        center_y - (ascent - descent) / 2.0);
    CGContextSetAlpha(context, alpha);
    CTLineDraw(line, context);
    CGContextSetAlpha(context, 1.0);
}

static CTLineRef CreateFittedLine(const char *text, double width, double *size,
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
        double line_width = CTLineGetTypographicBounds(line, &ascent, &descent, &leading);
        if (line_width <= width)
        {
            *size = current;
            return line;
        }
        CFRelease(line);
    }
    CTFontRef font = CTFontCreateWithName(font_name, minimum, NULL);
    CTLineRef line = CreateLine(text, font, alpha);
    CFRelease(font);
    *size = minimum;
    return line;
}

static void DrawTopLabel(CGContextRef context, int height)
{
    CTFontRef font = CTFontCreateWithName(FONT_BOLD, 21, NULL);
    CTLineRef line = CreateLine("EMBEDDED LYRICS", font, 0.55);
    CFRelease(font);
    if (line == NULL)
        return;
    CGFloat ascent = 0;
    CGFloat descent = 0;
    CGFloat leading = 0;
    CTLineGetTypographicBounds(line, &ascent, &descent, &leading);
    CGContextSetTextPosition(context, 76, height - 58 - ascent);
    CGContextSetAlpha(context, 1.0);
    CTLineDraw(line, context);
    CFRelease(line);
}

static void DrawStatus(CGContextRef context, int width, int height, const char *message)
{
    if (message == NULL)
        return;
    double size = 0;
    CTLineRef line = CreateFittedLine(message, width - 180, &size, 42, 24,
                                      FONT_REGULAR, 0.72);
    if (line == NULL)
        return;
    DrawCenteredLine(context, width, height * 0.5, line, 1.0);
    CFRelease(line);
}

static void DrawLyrics(CGContextRef context, int width, int height,
                       double position, const lyric_doc_t *doc)
{
    long current = lyric_doc_index_at(doc, position);
    double center_y = (double)height * 0.5;

    if (current < 0)
    {
        for (long index = 0; index < 3 && (size_t)index < doc->count; index++)
        {
            const char *text = doc->lines[index].text;
            if (text[0] == '\0')
                continue;
            double size = 0;
            double alpha = index == 0 ? 0.40 : (index == 1 ? 0.24 : 0.14);
            double offset = index == 0 ? 0 : (index == 1 ? -94.0 : -164.0);
            double preferred = index == 0 ? 36 : (index == 1 ? 30 : 26);
            CTLineRef line = CreateFittedLine(text, width - 280, &size,
                                              preferred, 20, FONT_REGULAR, alpha);
            if (line == NULL)
                continue;
            DrawCenteredLine(context, width, center_y + offset, line, 1.0);
            CFRelease(line);
        }
        return;
    }

    for (long delta = -2; delta <= 2; delta++)
    {
        long index = current + delta;
        if (index < 0 || (size_t)index >= doc->count)
            continue;
        const char *text = doc->lines[index].text;
        if (text[0] == '\0')
            continue;

        bool active = delta == 0;
        int distance = (int)labs(delta);
        double preferred;
        double minimum;
        double alpha;
        CFStringRef font_name;
        double offset;
        double max_width;

        if (active)
        {
            preferred = 58;
            minimum = 26;
            alpha = 1.0;
            font_name = FONT_BOLD;
            offset = 0;
            max_width = width - 180;
        }
        else if (distance == 1)
        {
            preferred = 34;
            minimum = 20;
            alpha = 0.56;
            font_name = FONT_REGULAR;
            offset = delta < 0 ? 98.0 : -98.0;
            max_width = width - 280;
        }
        else if (distance == 2)
        {
            preferred = 28;
            minimum = 18;
            alpha = 0.30;
            font_name = FONT_REGULAR;
            offset = delta < 0 ? 180.0 : -176.0;
            max_width = width - 360;
        }
        else
        {
            continue;
        }

        double used_size = 0;
        CTLineRef line = CreateFittedLine(text, max_width, &used_size,
                                          preferred, minimum, font_name, alpha);
        if (line == NULL)
            continue;
        if (active)
        {
            CGContextSaveGState(context);
            CGColorRef shadow = CGColorCreateGenericRGB(0.05, 0.15, 0.3, 0.9);
            CGContextSetShadowWithColor(context, CGSizeMake(0, 0), 20, shadow);
            CGColorRelease(shadow);
            DrawCenteredLine(context, width, center_y + offset, line, 1.0);
            CGContextRestoreGState(context);
        }
        else
            DrawCenteredLine(context, width, center_y + offset, line, 1.0);
        CFRelease(line);
    }
}

static void DrawProgress(CGContextRef context, int width, int height,
                         double position, double duration)
{
    if (duration <= 0)
        return;
    double progress = position / duration;
    if (progress < 0)
        progress = 0;
    if (progress > 1)
        progress = 1;

    double left = 76;
    double right = width - 76;
    double bar_y = 54;
    double bar_width = right - left;
    CGContextSetRGBFillColor(context, 1.0, 1.0, 1.0, 0.13);
    CGContextFillRect(context, CGRectMake(left, bar_y, bar_width, 3));
    CGContextSetRGBFillColor(context, 0.31, 0.85, 0.93, 0.95);
    CGContextFillRect(context, CGRectMake(left, bar_y, bar_width * progress, 3));

    int current_seconds = position > 0 ? (int)position : 0;
    int total_seconds = (int)duration;
    char timestamp[64];
    snprintf(timestamp, sizeof(timestamp), "%02d:%02d / %02d:%02d",
             current_seconds / 60, current_seconds % 60,
             total_seconds / 60, total_seconds % 60);
    CTFontRef font = CTFontCreateWithName(FONT_REGULAR, 19, NULL);
    CTLineRef line = CreateLine(timestamp, font, 0.45);
    CFRelease(font);
    if (line != NULL)
    {
        CGFloat ascent = 0;
        CGFloat descent = 0;
        CGFloat leading = 0;
        CTLineGetTypographicBounds(line, &ascent, &descent, &leading);
        CGContextSetTextPosition(context, left, 28);
        CGContextSetAlpha(context, 1.0);
        CTLineDraw(line, context);
        CFRelease(line);
    }
    (void)height;
}

void RenderLyricsFrame(CGContextRef context, int width, int height,
                       double position, double duration,
                       const lyric_doc_t *doc, const char *message)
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

    CGFloat glow_colors[] = {
        0.16, 0.46, 0.72, 0.20,
        0.16, 0.46, 0.72, 0.0
    };
    CGFloat glow_locations[] = { 0.0, 1.0 };
    CGGradientRef glow = CGGradientCreateWithColorComponents(
        space, glow_colors, glow_locations, 2);
    CGContextDrawRadialGradient(context, glow,
        CGPointMake(width / 2.0, height / 2.0), 0,
        CGPointMake(width / 2.0, height / 2.0), width * 0.42, 0);
    CGGradientRelease(glow);
    CGColorSpaceRelease(space);

    DrawTopLabel(context, height);
    if (doc != NULL && doc->count > 0)
        DrawLyrics(context, width, height, position, doc);
    else
        DrawStatus(context, width, height, message);
    DrawProgress(context, width, height, position, duration);
}

#include "lyrics.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static char *DuplicateRange(const char *start, size_t length)
{
    char *copy = malloc(length + 1);
    if (copy == NULL)
        return NULL;
    memcpy(copy, start, length);
    copy[length] = '\0';
    return copy;
}

void lyric_doc_init(lyric_doc_t *doc)
{
    memset(doc, 0, sizeof(*doc));
}

void lyric_doc_clear(lyric_doc_t *doc)
{
    for (size_t i = 0; i < doc->count; i++)
        free(doc->lines[i].text);
    free(doc->lines);
    memset(doc, 0, sizeof(*doc));
}

static int AddLine(lyric_doc_t *doc, double time, const char *text)
{
    if (doc->count == doc->capacity)
    {
        size_t capacity = doc->capacity == 0 ? 32 : doc->capacity * 2;
        lyric_line_t *lines = realloc(doc->lines, capacity * sizeof(*lines));
        if (lines == NULL)
            return LYRIC_LOAD_NOMEM;
        doc->lines = lines;
        doc->capacity = capacity;
    }
    char *copy = strdup(text);
    if (copy == NULL)
        return LYRIC_LOAD_NOMEM;
    doc->lines[doc->count].time = time;
    doc->lines[doc->count].text = copy;
    doc->count++;
    return LYRIC_LOAD_OK;
}

static bool ParseTimestamp(const char *text, const char **end, double *seconds)
{
    if (text[0] != '[')
        return false;
    const char *cursor = text + 1;
    if (!isdigit((unsigned char)*cursor))
        return false;
    unsigned long minutes = 0;
    while (isdigit((unsigned char)*cursor))
    {
        minutes = minutes * 10 + (unsigned long)(*cursor - '0');
        cursor++;
    }
    if (*cursor++ != ':')
        return false;
    if (!isdigit((unsigned char)*cursor))
        return false;
    unsigned long whole_seconds = 0;
    while (isdigit((unsigned char)*cursor))
    {
        whole_seconds = whole_seconds * 10 + (unsigned long)(*cursor - '0');
        cursor++;
    }
    double fraction = 0.0;
    if (*cursor == '.' || *cursor == ':')
    {
        cursor++;
        double scale = 0.1;
        int digits = 0;
        while (isdigit((unsigned char)*cursor))
        {
            fraction += (double)(*cursor - '0') * scale;
            scale *= 0.1;
            digits++;
            cursor++;
        }
        if (digits == 0)
            return false;
    }
    if (*cursor++ != ']')
        return false;
    *seconds = (double)minutes * 60.0 + (double)whole_seconds + fraction;
    *end = cursor;
    return true;
}

static bool IsWordTimestamp(const char *text, const char **end)
{
    if (text[0] != '<')
        return false;
    const char *cursor = text + 1;
    if (!isdigit((unsigned char)*cursor))
        return false;
    while (isdigit((unsigned char)*cursor))
        cursor++;
    if (*cursor++ != ':')
        return false;
    while (isdigit((unsigned char)*cursor))
        cursor++;
    if (*cursor == '.' || *cursor == ':')
    {
        cursor++;
        while (isdigit((unsigned char)*cursor))
            cursor++;
    }
    if (*cursor++ != '>')
        return false;
    *end = cursor;
    return true;
}

static char *StripWordTimestamps(const char *text, size_t length)
{
    char *clean = malloc(length + 1);
    if (clean == NULL)
        return NULL;
    size_t source = 0;
    size_t target = 0;
    while (source < length)
    {
        const char *end = NULL;
        if (text[source] == '<' && IsWordTimestamp(text + source, &end))
        {
            source = (size_t)(end - text);
            continue;
        }
        clean[target++] = text[source++];
    }
    while (target > 0 && isspace((unsigned char)clean[target - 1]))
        target--;
    size_t start = 0;
    while (start < target && isspace((unsigned char)clean[start]))
        start++;
    if (start > 0)
        memmove(clean, clean + start, target - start);
    target -= start;
    clean[target] = '\0';
    return clean;
}

static int CompareLines(const void *left, const void *right)
{
    const lyric_line_t *a = left;
    const lyric_line_t *b = right;
    if (a->time < b->time)
        return -1;
    if (a->time > b->time)
        return 1;
    return 0;
}

int lyric_doc_parse_lrc(lyric_doc_t *doc, const char *text)
{
    lyric_doc_clear(doc);
    double offset_ms = 0.0;
    if ((unsigned char)text[0] == 0xEF &&
        (unsigned char)text[1] == 0xBB &&
        (unsigned char)text[2] == 0xBF)
        text += 3;

    const char *line_start = text;
    while (*line_start != '\0')
    {
        const char *line_end = strchr(line_start, '\n');
        if (line_end == NULL)
            line_end = line_start + strlen(line_start);
        size_t line_length = (size_t)(line_end - line_start);
        if (line_length > 0 && line_start[line_length - 1] == '\r')
            line_length--;

        const char *cursor = line_start;
        const char *limit = line_start + line_length;
        double stamps[64];
        size_t stamp_count = 0;
        while (cursor < limit)
        {
            const char *end = NULL;
            double stamp = 0.0;
            if (!ParseTimestamp(cursor, &end, &stamp) || end > limit)
                break;
            if (stamp_count < sizeof(stamps) / sizeof(stamps[0]))
                stamps[stamp_count++] = stamp;
            cursor = end;
        }

        if (stamp_count == 0)
        {
            const char *offset = NULL;
            size_t remaining = (size_t)(limit - cursor);
            if (remaining >= 9 && strncasecmp(cursor, "[offset:", 8) == 0)
                offset = cursor + 8;
            if (offset != NULL)
            {
                char value[64];
                size_t n = 0;
                while (offset + n < limit && n + 1 < sizeof(value) &&
                       offset[n] != ']' && !isspace((unsigned char)offset[n]))
                {
                    value[n] = offset[n];
                    n++;
                }
                value[n] = '\0';
                offset_ms = strtod(value, NULL);
            }
        }
        else
        {
            size_t text_length = (size_t)(limit - cursor);
            char *clean = StripWordTimestamps(cursor, text_length);
            if (clean == NULL)
            {
                lyric_doc_clear(doc);
                return LYRIC_LOAD_NOMEM;
            }
            for (size_t i = 0; i < stamp_count; i++)
            {
                int result = AddLine(doc, stamps[i], clean);
                if (result != LYRIC_LOAD_OK)
                {
                    free(clean);
                    lyric_doc_clear(doc);
                    return result;
                }
            }
            free(clean);
        }

        if (*line_end == '\0')
            break;
        line_start = line_end + 1;
    }

    if (doc->count == 0)
    {
        lyric_doc_clear(doc);
        return LYRIC_LOAD_NO_TIMESTAMPS;
    }
    for (size_t i = 0; i < doc->count; i++)
        doc->lines[i].time -= offset_ms / 1000.0;
    qsort(doc->lines, doc->count, sizeof(*doc->lines), CompareLines);
    return LYRIC_LOAD_OK;
}

static uint32_t ReadLE32(const uint8_t *data)
{
    return (uint32_t)data[0] |
           (uint32_t)data[1] << 8 |
           (uint32_t)data[2] << 16 |
           (uint32_t)data[3] << 24;
}

static int ParseVorbisComment(lyric_doc_t *doc, const uint8_t *data, size_t size)
{
    if (size < 8)
        return LYRIC_LOAD_FORMAT;
    uint32_t vendor_length = ReadLE32(data);
    size_t cursor = 4;
    if ((size_t)vendor_length > size - cursor)
        return LYRIC_LOAD_FORMAT;
    cursor += vendor_length;
    if (size - cursor < 4)
        return LYRIC_LOAD_FORMAT;
    uint32_t comment_count = ReadLE32(data + cursor);
    cursor += 4;

    char *candidate = NULL;
    for (uint32_t i = 0; i < comment_count; i++)
    {
        if (size - cursor < 4)
        {
            free(candidate);
            return LYRIC_LOAD_FORMAT;
        }
        uint32_t length = ReadLE32(data + cursor);
        cursor += 4;
        if ((size_t)length > size - cursor)
        {
            free(candidate);
            return LYRIC_LOAD_FORMAT;
        }
        const char *comment = (const char *)(data + cursor);
        cursor += length;
        const char *separator = memchr(comment, '=', length);
        if (separator == NULL)
            continue;
        size_t key_length = (size_t)(separator - comment);
        bool is_lyrics = (key_length == 6 && strncasecmp(comment, "LYRICS", 6) == 0) ||
                         (key_length == 12 && strncasecmp(comment, "SYNCEDLYRICS", 12) == 0) ||
                         (key_length == 14 && strncasecmp(comment, "UNSYNCEDLYRICS", 14) == 0);
        if (!is_lyrics || candidate != NULL)
            continue;
        size_t value_length = length - key_length - 1;
        candidate = DuplicateRange(separator + 1, value_length);
        if (candidate == NULL)
            return LYRIC_LOAD_NOMEM;
    }
    if (candidate == NULL)
        return LYRIC_LOAD_NO_TAG;
    int result = lyric_doc_parse_lrc(doc, candidate);
    free(candidate);
    return result;
}

int lyric_doc_load_flac(lyric_doc_t *doc, const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL)
        return LYRIC_LOAD_IO;
    unsigned char magic[4];
    if (fread(magic, 1, 4, file) != 4 ||
        memcmp(magic, "fLaC", 4) != 0)
    {
        fclose(file);
        return LYRIC_LOAD_FORMAT;
    }

    int result = LYRIC_LOAD_NO_TAG;
    for (;;)
    {
        unsigned char header[4];
        if (fread(header, 1, 4, file) != 4)
        {
            result = LYRIC_LOAD_FORMAT;
            break;
        }
        size_t length = ((size_t)header[1] << 16) |
                        ((size_t)header[2] << 8) |
                        (size_t)header[3];
        bool is_last = (header[0] & 0x80) != 0;
        unsigned int type = header[0] & 0x7F;
        if (type == 4)
        {
            if (length > 64U * 1024U * 1024U)
            {
                result = LYRIC_LOAD_FORMAT;
                break;
            }
            uint8_t *block = malloc(length == 0 ? 1 : length);
            if (block == NULL)
            {
                result = LYRIC_LOAD_NOMEM;
                break;
            }
            if (fread(block, 1, length, file) != length)
            {
                free(block);
                result = LYRIC_LOAD_FORMAT;
                break;
            }
            result = ParseVorbisComment(doc, block, length);
            free(block);
            break;
        }
        if (fseek(file, (long)length, SEEK_CUR) != 0)
        {
            result = LYRIC_LOAD_FORMAT;
            break;
        }
        if (is_last)
            break;
    }
    fclose(file);
    return result;
}

long lyric_doc_index_at(const lyric_doc_t *doc, double seconds)
{
    size_t low = 0;
    size_t high = doc->count;
    while (low < high)
    {
        size_t middle = low + (high - low) / 2;
        if (doc->lines[middle].time <= seconds + 0.0005)
            low = middle + 1;
        else
            high = middle;
    }
    if (low == 0)
        return -1;
    return (long)(low - 1);
}

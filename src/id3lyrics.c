#include "lyrics.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static uint32_t ReadBE32(const uint8_t *data)
{
    return (uint32_t)data[0] << 24 |
           (uint32_t)data[1] << 16 |
           (uint32_t)data[2] << 8 |
           (uint32_t)data[3];
}

static uint32_t ReadSynchsafe32(const uint8_t *data)
{
    return ((uint32_t)(data[0] & 0x7F) << 21) |
           ((uint32_t)(data[1] & 0x7F) << 14) |
           ((uint32_t)(data[2] & 0x7F) << 7) |
           (uint32_t)(data[3] & 0x7F);
}

static char *DecodeId3String(unsigned int encoding, const uint8_t *data,
                             size_t length)
{
    size_t capacity = length * 2 + 1;
    char *result = malloc(capacity);
    if (result == NULL)
        return NULL;
    size_t used = 0;
    size_t cursor = 0;

    if (encoding == 0 || encoding == 3)
    {
        while (cursor < length && data[cursor] != 0)
        {
            if (encoding == 0 && data[cursor] >= 0x80)
            {
                result[used++] = (char)(0xC0 | (data[cursor] >> 6));
                result[used++] = (char)(0x80 | (data[cursor] & 0x3F));
            }
            else
                result[used++] = (char)data[cursor];
            cursor++;
        }
        result[used] = '\0';
        return result;
    }

    if (encoding != 1 && encoding != 2)
    {
        free(result);
        return NULL;
    }

    bool little_endian = encoding == 1;
    if (encoding == 1 && length >= 2)
    {
        if (data[0] == 0xFE && data[1] == 0xFF)
        {
            little_endian = false;
            cursor = 2;
        }
        else if (data[0] == 0xFF && data[1] == 0xFE)
        {
            little_endian = true;
            cursor = 2;
        }
    }

    while (cursor + 1 < length)
    {
        uint16_t unit = little_endian
            ? (uint16_t)(data[cursor] | (uint16_t)data[cursor + 1] << 8)
            : (uint16_t)((uint16_t)data[cursor] << 8 | data[cursor + 1]);
        cursor += 2;
        if (unit == 0)
            break;
        uint32_t codepoint = unit;
        if (unit >= 0xD800 && unit <= 0xDBFF && cursor + 1 < length)
        {
            uint16_t low = little_endian
                ? (uint16_t)(data[cursor] | (uint16_t)data[cursor + 1] << 8)
                : (uint16_t)((uint16_t)data[cursor] << 8 | data[cursor + 1]);
            if (low >= 0xDC00 && low <= 0xDFFF)
            {
                codepoint = 0x10000 +
                    (((uint32_t)unit - 0xD800) << 10) +
                    ((uint32_t)low - 0xDC00);
                cursor += 2;
            }
        }
        if (codepoint < 0x80)
            result[used++] = (char)codepoint;
        else if (codepoint < 0x800)
        {
            result[used++] = (char)(0xC0 | (codepoint >> 6));
            result[used++] = (char)(0x80 | (codepoint & 0x3F));
        }
        else if (codepoint < 0x10000)
        {
            result[used++] = (char)(0xE0 | (codepoint >> 12));
            result[used++] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
            result[used++] = (char)(0x80 | (codepoint & 0x3F));
        }
        else
        {
            result[used++] = (char)(0xF0 | (codepoint >> 18));
            result[used++] = (char)(0x80 | ((codepoint >> 12) & 0x3F));
            result[used++] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
            result[used++] = (char)(0x80 | (codepoint & 0x3F));
        }
    }
    result[used] = '\0';
    return result;
}

static size_t FindId3Terminator(unsigned int encoding, const uint8_t *data,
                                size_t length)
{
    size_t step = (encoding == 1 || encoding == 2) ? 2 : 1;
    for (size_t i = 0; i + step <= length; i += step)
    {
        if (step == 1 && data[i] == 0)
            return i;
        if (step == 2 && data[i] == 0 && data[i + 1] == 0)
            return i;
    }
    return SIZE_MAX;
}

static bool LooksLikeLyricsDescription(const char *description)
{
    return description != NULL &&
           (strcasecmp(description, "LYRICS") == 0 ||
            strcasecmp(description, "UNSYNCEDLYRICS") == 0);
}

static int ParseLyricFrame(lyric_doc_t *doc, const uint8_t *body, size_t length,
                           bool text_description)
{
    if (length < 4)
        return LYRIC_LOAD_FORMAT;
    unsigned int encoding = body[0];
    const uint8_t *payload = body + 4;
    size_t payload_length = length - 4;
    size_t terminator = FindId3Terminator(encoding, payload, payload_length);
    if (terminator == SIZE_MAX)
        return LYRIC_LOAD_FORMAT;

    size_t unit = (encoding == 1 || encoding == 2) ? 2 : 1;
    const uint8_t *text = payload + terminator + unit;
    size_t text_length = payload_length - terminator - unit;
    if (text_description)
    {
        char *description = DecodeId3String(encoding, payload, terminator);
        bool wanted = LooksLikeLyricsDescription(description);
        free(description);
        if (!wanted)
            return LYRIC_LOAD_NO_TAG;
    }
    char *decoded = DecodeId3String(encoding, text, text_length);
    if (decoded == NULL)
        return LYRIC_LOAD_NOMEM;
    int result = lyric_doc_parse_lrc(doc, decoded);
    free(decoded);
    return result;
}

int lyric_doc_load_mp3(lyric_doc_t *doc, const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL)
        return LYRIC_LOAD_IO;
    uint8_t header[10];
    if (fread(header, 1, sizeof(header), file) != sizeof(header) ||
        memcmp(header, "ID3", 3) != 0)
    {
        fclose(file);
        return LYRIC_LOAD_FORMAT;
    }
    unsigned int major = header[3];
    if (major != 3 && major != 4)
    {
        fclose(file);
        return LYRIC_LOAD_FORMAT;
    }
    uint32_t tag_size = ReadSynchsafe32(header + 6);
    if (tag_size > 64U * 1024U * 1024U)
    {
        fclose(file);
        return LYRIC_LOAD_FORMAT;
    }
    uint8_t *tag = malloc(tag_size == 0 ? 1 : tag_size);
    if (tag == NULL)
    {
        fclose(file);
        return LYRIC_LOAD_NOMEM;
    }
    if (fread(tag, 1, tag_size, file) != tag_size)
    {
        free(tag);
        fclose(file);
        return LYRIC_LOAD_FORMAT;
    }
    fclose(file);

    size_t tag_length = tag_size;
    if (header[5] & 0x80)
    {
        size_t target = 0;
        for (size_t i = 0; i < tag_size; i++)
        {
            tag[target++] = tag[i];
            if (tag[i] == 0xFF && i + 1 < tag_size && tag[i + 1] == 0x00)
                i++;
        }
        tag_length = target;
    }

    size_t cursor = 0;
    if (header[5] & 0x40)
    {
        if (tag_length < 4)
        {
            free(tag);
            return LYRIC_LOAD_FORMAT;
        }
        uint32_t extended = major == 4 ? ReadSynchsafe32(tag) : ReadBE32(tag) + 4;
        if (extended > tag_length)
        {
            free(tag);
            return LYRIC_LOAD_FORMAT;
        }
        cursor = extended;
    }

    int saved_result = LYRIC_LOAD_NO_TAG;
    while (cursor + 10 <= tag_length)
    {
        if (tag[cursor] == 0)
            break;
        char id[5];
        memcpy(id, tag + cursor, 4);
        id[4] = '\0';
        bool is_uslt = strcmp(id, "USLT") == 0;
        bool is_txxx = strcmp(id, "TXXX") == 0;
        uint32_t frame_size = major == 4
            ? ReadSynchsafe32(tag + cursor + 4)
            : ReadBE32(tag + cursor + 4);
        if ((size_t)frame_size > tag_length - cursor - 10)
            break;
        if (is_uslt || is_txxx)
        {
            int result = ParseLyricFrame(doc, tag + cursor + 10, frame_size, is_txxx);
            if (result == LYRIC_LOAD_OK)
            {
                free(tag);
                return LYRIC_LOAD_OK;
            }
            if (result == LYRIC_LOAD_NOMEM)
            {
                free(tag);
                return result;
            }
            if (result == LYRIC_LOAD_NO_TIMESTAMPS)
                saved_result = result;
            else if (saved_result == LYRIC_LOAD_NO_TAG && result == LYRIC_LOAD_FORMAT)
                saved_result = result;
        }
        cursor += 10 + frame_size;
    }
    free(tag);
    lyric_doc_clear(doc);
    return saved_result;
}

int lyric_doc_load_audio(lyric_doc_t *doc, const char *path)
{
    const char *dot = strrchr(path, '.');
    if (dot != NULL && strcasecmp(dot, ".flac") == 0)
        return lyric_doc_load_flac(doc, path);
    if (dot != NULL && strcasecmp(dot, ".mp3") == 0)
        return lyric_doc_load_mp3(doc, path);
    return LYRIC_LOAD_UNSUPPORTED;
}

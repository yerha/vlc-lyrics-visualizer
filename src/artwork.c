#include "artwork.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define ARTWORK_LIMIT (64U * 1024U * 1024U)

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

void artwork_clear(artwork_t *artwork)
{
    free(artwork->data);
    artwork->data = NULL;
    artwork->size = 0;
}

static int ReplaceArtwork(artwork_t *artwork, const uint8_t *data, size_t size)
{
    unsigned char *copy = malloc(size == 0 ? 1 : size);
    if (copy == NULL)
        return -4;
    memcpy(copy, data, size);
    free(artwork->data);
    artwork->data = copy;
    artwork->size = size;
    return 0;
}

static int ExtractFlacPicture(const uint8_t *block, size_t size,
                              artwork_t *artwork, unsigned int *picture_type)
{
    if (size < 32)
        return -3;
    *picture_type = ReadBE32(block);
    size_t cursor = 4;
    uint32_t mime_length = ReadBE32(block + cursor);
    cursor += 4;
    if ((size_t)mime_length > size - cursor)
        return -3;
    cursor += mime_length;
    if (size - cursor < 4)
        return -3;
    uint32_t description_length = ReadBE32(block + cursor);
    cursor += 4;
    if ((size_t)description_length > size - cursor)
        return -3;
    cursor += description_length;
    if (size - cursor < 20)
        return -3;
    cursor += 16;
    uint32_t data_length = ReadBE32(block + cursor);
    cursor += 4;
    if ((size_t)data_length != size - cursor || data_length == 0)
        return -3;
    return ReplaceArtwork(artwork, block + cursor, data_length);
}

static int LoadFlacArtwork(const char *path, artwork_t *artwork)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL)
        return -1;
    uint8_t magic[4];
    if (fread(magic, 1, 4, file) != 4 || memcmp(magic, "fLaC", 4) != 0)
    {
        fclose(file);
        return -3;
    }

    int result = -2;
    bool have_fallback = false;
    for (;;)
    {
        uint8_t header[4];
        if (fread(header, 1, 4, file) != 4)
        {
            result = -3;
            break;
        }
        size_t length = ((size_t)header[1] << 16) |
                        ((size_t)header[2] << 8) |
                        (size_t)header[3];
        bool is_last = (header[0] & 0x80) != 0;
        unsigned int type = header[0] & 0x7F;
        if (type == 6 && length <= ARTWORK_LIMIT)
        {
            uint8_t *block = malloc(length == 0 ? 1 : length);
            if (block == NULL)
            {
                result = -4;
                break;
            }
            if (fread(block, 1, length, file) != length)
            {
                free(block);
                result = -3;
                break;
            }
            unsigned int picture_type = 0;
            artwork_t candidate = { 0 };
            int parse_result = ExtractFlacPicture(block, length, &candidate,
                                                  &picture_type);
            free(block);
            if (parse_result == 0)
            {
                if (picture_type == 3)
                {
                    artwork_clear(artwork);
                    *artwork = candidate;
                    result = 0;
                    break;
                }
                if (!have_fallback)
                {
                    artwork_clear(artwork);
                    *artwork = candidate;
                    have_fallback = true;
                    result = 0;
                }
                else
                    artwork_clear(&candidate);
            }
        }
        else if (type != 6)
        {
            if (fseek(file, (long)length, SEEK_CUR) != 0)
            {
                result = -3;
                break;
            }
        }
        else if (fseek(file, (long)length, SEEK_CUR) != 0)
        {
            result = -3;
            break;
        }
        if (is_last)
            break;
    }
    fclose(file);
    if (result != 0)
        artwork_clear(artwork);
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

static int ExtractApic(const uint8_t *body, size_t length, artwork_t *artwork,
                       unsigned int *picture_type)
{
    if (length < 6)
        return -3;
    unsigned int encoding = body[0];
    size_t cursor = 1;
    while (cursor < length && body[cursor] != 0)
        cursor++;
    if (cursor >= length)
        return -3;
    cursor++;
    if (cursor >= length)
        return -3;
    *picture_type = body[cursor++];
    size_t description_length = FindId3Terminator(
        encoding, body + cursor, length - cursor);
    if (description_length == SIZE_MAX)
        return -3;
    cursor += description_length;
    cursor += (encoding == 1 || encoding == 2) ? 2 : 1;
    if (cursor >= length)
        return -3;
    return ReplaceArtwork(artwork, body + cursor, length - cursor);
}

static int LoadMp3Artwork(const char *path, artwork_t *artwork)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL)
        return -1;
    uint8_t header[10];
    if (fread(header, 1, sizeof(header), file) != sizeof(header) ||
        memcmp(header, "ID3", 3) != 0 ||
        (header[3] != 3 && header[3] != 4))
    {
        fclose(file);
        return -3;
    }
    unsigned int major = header[3];
    uint32_t tag_size = ReadSynchsafe32(header + 6);
    if (tag_size > ARTWORK_LIMIT)
    {
        fclose(file);
        return -3;
    }
    uint8_t *tag = malloc(tag_size == 0 ? 1 : tag_size);
    if (tag == NULL)
    {
        fclose(file);
        return -4;
    }
    if (fread(tag, 1, tag_size, file) != tag_size)
    {
        free(tag);
        fclose(file);
        return -3;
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
    if (header[5] & 0x40 && tag_length >= 4)
    {
        uint32_t extended = major == 4 ? ReadSynchsafe32(tag) : ReadBE32(tag) + 4;
        if (extended > tag_length)
        {
            free(tag);
            return -3;
        }
        cursor = extended;
    }
    int result = -2;
    bool have_fallback = false;
    while (cursor + 10 <= tag_length)
    {
        if (tag[cursor] == 0)
            break;
        char id[5];
        memcpy(id, tag + cursor, 4);
        id[4] = '\0';
        uint32_t frame_size = major == 4
            ? ReadSynchsafe32(tag + cursor + 4)
            : ReadBE32(tag + cursor + 4);
        if ((size_t)frame_size > tag_length - cursor - 10)
            break;
        if (strcmp(id, "APIC") == 0)
        {
            unsigned int picture_type = 0;
            artwork_t candidate = { 0 };
            int parse_result = ExtractApic(tag + cursor + 10, frame_size,
                                           &candidate, &picture_type);
            if (parse_result == 0)
            {
                if (picture_type == 3)
                {
                    artwork_clear(artwork);
                    *artwork = candidate;
                    result = 0;
                    break;
                }
                if (!have_fallback)
                {
                    artwork_clear(artwork);
                    *artwork = candidate;
                    have_fallback = true;
                    result = 0;
                }
                else
                    artwork_clear(&candidate);
            }
        }
        cursor += 10 + frame_size;
    }
    free(tag);
    if (result != 0)
        artwork_clear(artwork);
    return result;
}

int artwork_load(const char *path, artwork_t *artwork)
{
    artwork->data = NULL;
    artwork->size = 0;
    const char *dot = strrchr(path, '.');
    if (dot != NULL && strcasecmp(dot, ".flac") == 0)
        return LoadFlacArtwork(path, artwork);
    if (dot != NULL && strcasecmp(dot, ".mp3") == 0)
        return LoadMp3Artwork(path, artwork);
    return -5;
}

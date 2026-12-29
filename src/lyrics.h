#ifndef LYRICS_H
#define LYRICS_H

#include <stddef.h>

typedef struct
{
    double time;
    char *text;
} lyric_line_t;

typedef struct
{
    lyric_line_t *lines;
    size_t count;
    size_t capacity;
} lyric_doc_t;

enum
{
    LYRIC_LOAD_OK = 0,
    LYRIC_LOAD_IO = -1,
    LYRIC_LOAD_FORMAT = -2,
    LYRIC_LOAD_NO_TAG = -3,
    LYRIC_LOAD_NO_TIMESTAMPS = -4,
    LYRIC_LOAD_NOMEM = -5,
    LYRIC_LOAD_UNSUPPORTED = -6
};

void lyric_doc_init(lyric_doc_t *doc);
void lyric_doc_clear(lyric_doc_t *doc);
int lyric_doc_load_flac(lyric_doc_t *doc, const char *path);
int lyric_doc_load_mp3(lyric_doc_t *doc, const char *path);
int lyric_doc_load_audio(lyric_doc_t *doc, const char *path);
int lyric_doc_parse_lrc(lyric_doc_t *doc, const char *text);
long lyric_doc_index_at(const lyric_doc_t *doc, double seconds);

#endif

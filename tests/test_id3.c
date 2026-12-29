#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/lyrics.h"

static void WriteBE32(unsigned char *target, unsigned int value)
{
    target[0] = (unsigned char)(value >> 24);
    target[1] = (unsigned char)(value >> 16);
    target[2] = (unsigned char)(value >> 8);
    target[3] = (unsigned char)value;
}

int main(void)
{
    const char *text = "[ti:Test]\r\n[00:01.50]hello\r\n[00:02.00]world\r\n";
    const char *language = "eng";
    size_t text_length = strlen(text);
    size_t payload_length = 1 + 3 + 1 + text_length;
    size_t tag_data_length = 10 + payload_length;
    size_t tag_length = 10 + tag_data_length;
    unsigned char tag[128] = { 0 };
    assert(tag_length < sizeof(tag));
    memcpy(tag, "ID3", 3);
    tag[3] = 3;
    tag[6] = (unsigned char)(tag_data_length >> 7);
    tag[9] = (unsigned char)(tag_data_length & 0x7F);
    memcpy(tag + 10, "USLT", 4);
    WriteBE32(tag + 14, (unsigned int)payload_length);
    tag[20] = 3;
    memcpy(tag + 21, language, 3);
    tag[24] = 0;
    memcpy(tag + 25, text, text_length);

    const char *path = "/tmp/lyricsviz-test-id3.mp3";
    FILE *file = fopen(path, "wb");
    assert(file != NULL);
    assert(fwrite(tag, 1, tag_length, file) == tag_length);
    fclose(file);

    lyric_doc_t doc;
    lyric_doc_init(&doc);
    assert(lyric_doc_load_audio(&doc, path) == LYRIC_LOAD_OK);
    assert(doc.count == 2);
    assert(doc.lines[0].time == 1.5);
    assert(strcmp(doc.lines[0].text, "hello") == 0);
    assert(lyric_doc_index_at(&doc, 1.49) == -1);
    assert(lyric_doc_index_at(&doc, 1.5) == 0);
    assert(lyric_doc_index_at(&doc, 2.0) == 1);
    lyric_doc_clear(&doc);
    unlink(path);
    puts("MP3 ID3 lyric test passed");
    return 0;
}

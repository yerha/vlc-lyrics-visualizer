#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/lyrics.h"

int main(void)
{
    lyric_doc_t doc;
    lyric_doc_init(&doc);
    const char *text =
        "[ti:Test]\n"
        "[offset:+500]\n"
        "[00:10.00]first\n"
        "[00:20.00][00:30.00]chorus\n"
        "[00:40.50] <00:40.50>words <00:41.00>now\n"
        "[00:50.25]\n";
    assert(lyric_doc_parse_lrc(&doc, text) == LYRIC_LOAD_OK);
    assert(doc.count == 5);
    assert(doc.lines[0].time == 9.5);
    assert(doc.lines[1].time == 19.5);
    assert(doc.lines[2].time == 29.5);
    assert(doc.lines[3].time == 40.0);
    assert(doc.lines[4].time == 49.75);
    assert(lyric_doc_index_at(&doc, 9.49) == -1);
    assert(lyric_doc_index_at(&doc, 9.5) == 0);
    assert(lyric_doc_index_at(&doc, 19.5) == 1);
    assert(lyric_doc_index_at(&doc, 29.5) == 2);
    assert(lyric_doc_index_at(&doc, 50.0) == 4);
    assert(strcmp(doc.lines[3].text, "words now") == 0);
    assert(doc.lines[4].text[0] == '\0');
    lyric_doc_clear(&doc);

    lyric_doc_init(&doc);
    assert(lyric_doc_parse_lrc(&doc, "[ti:No timestamps]\nplain text\n") ==
           LYRIC_LOAD_NO_TIMESTAMPS);
    assert(doc.count == 0);
    lyric_doc_clear(&doc);

    lyric_doc_init(&doc);
    assert(lyric_doc_parse_lrc(&doc, "[01:02:500]colon fraction\n") ==
           LYRIC_LOAD_OK);
    assert(doc.count == 1);
    assert(doc.lines[0].time == 62.5);
    lyric_doc_clear(&doc);

    puts("lyrics parser tests passed");
    return 0;
}

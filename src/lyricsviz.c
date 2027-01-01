#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <vlc_common.h>
#include <vlc_plugin.h>
#include <vlc_filter.h>
#include <vlc_aout.h>
#include <vlc_vout.h>
#include <vlc_picture.h>
#include <vlc_block.h>
#include <vlc_playlist.h>
#include <vlc_input.h>
#include <vlc_input_item.h>
#include <vlc_es.h>
#include <vlc_url.h>

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "artwork.h"
#include "cover.h"
#include "lyrics.h"
#include "render.h"

#define DESIGN_WIDTH 1280
#define DESIGN_HEIGHT 720
#define RENDER_SCALE 2
#define FRAME_WIDTH (DESIGN_WIDTH * RENDER_SCALE)
#define FRAME_HEIGHT (DESIGN_HEIGHT * RENDER_SCALE)
#define FRAME_INTERVAL 66666

typedef struct filter_sys_t
{
    vout_thread_t *vout;
    video_format_t format;
    playlist_t *playlist;
    char *uri;
    char *title;
    char *artist;
    char *album;
    CGImageRef cover;
    CGImageRef background;
    lyric_doc_t lyrics;
    int lyric_status;
    double position;
    double duration;
    vlc_tick_t last_frame;
    long last_logged_index;
    bool snapshot_saved;
} filter_sys_t;

static block_t *Process(filter_t *filter, block_t *block);

static void ReleaseVout(filter_t *filter, filter_sys_t *sys)
{
    if (sys->vout != NULL)
    {
        aout_filter_RequestVout(filter, sys->vout, NULL);
        sys->vout = NULL;
    }
}

static playlist_t *FindPlaylist(filter_t *filter)
{
    playlist_t *playlist = NULL;
    vlc_list_t *children = vlc_list_children(filter->obj.libvlc);
    if (children == NULL)
        return NULL;
    for (int i = 0; i < children->i_count; i++)
    {
        vlc_object_t *child = children->p_values[i].p_address;
        if (child != NULL && child->obj.object_type != NULL &&
            strcmp(child->obj.object_type, "playlist") == 0)
        {
            playlist = (playlist_t *)vlc_object_hold(child);
            break;
        }
    }
    vlc_list_release(children);
    return playlist;
}

static bool CurrentInputHasVideo(playlist_t *playlist)
{
    input_thread_t *input = playlist_CurrentInput(playlist);
    if (input == NULL)
        return false;

    input_item_t *item = input_GetItem(input);
    bool has_video = false;
    if (item != NULL)
    {
        vlc_mutex_lock(&item->lock);
        for (int i = 0; i < item->i_es; i++)
        {
            if (item->es[i] != NULL && item->es[i]->i_cat == VIDEO_ES)
            {
                has_video = true;
                break;
            }
        }
        vlc_mutex_unlock(&item->lock);
    }
    vlc_object_release(input);
    return has_video;
}

static bool ReadCurrentPlayback(playlist_t *playlist, char **uri,
                                double *position, double *duration)
{
    input_thread_t *input = playlist_CurrentInput(playlist);
    if (input == NULL)
        return false;

    input_item_t *item = input_GetItem(input);
    if (item == NULL)
    {
        vlc_object_release(input);
        return false;
    }

    *uri = input_item_GetURI(item);
    int64_t time = 0;
    int64_t length = 0;
    input_Control(input, INPUT_GET_TIME, &time);
    input_Control(input, INPUT_GET_LENGTH, &length);
    *position = time > 0 ? (double)time / (double)CLOCK_FREQ : 0.0;
    *duration = length > 0 ? (double)length / (double)CLOCK_FREQ : 0.0;
    vlc_object_release(input);
    return *uri != NULL;
}

static const char *StatusMessage(const filter_sys_t *sys, bool has_media)
{
    if (!has_media)
        return "等待播放音频…";
    if (sys->lyrics.count > 0)
        return NULL;
    switch (sys->lyric_status)
    {
        case LYRIC_LOAD_NO_TAG:
            return "文件里没有歌词标签";
        case LYRIC_LOAD_NO_TIMESTAMPS:
            return "LYRICS 标签里没有时间戳";
        case LYRIC_LOAD_IO:
            return "读取歌词标签失败";
        case LYRIC_LOAD_NOMEM:
            return "内存不足，无法读取歌词";
        case LYRIC_LOAD_FORMAT:
            return "无法解析这个文件的歌词标签";
        case LYRIC_LOAD_UNSUPPORTED:
            return "目前只显示 FLAC 和 MP3 的内嵌歌词";
        default:
            return "没有可显示的歌词";
    }
}

static char *TakeMeta(input_item_t *item, vlc_meta_type_t type)
{
    char *value = input_item_GetMeta(item, type);
    if (value != NULL && value[0] == '\0')
    {
        free(value);
        value = NULL;
    }
    return value;
}

static void LoadTrackInfo(filter_sys_t *sys)
{
    input_thread_t *input = playlist_CurrentInput(sys->playlist);
    if (input == NULL)
        return;
    input_item_t *item = input_GetItem(input);
    if (item == NULL)
    {
        vlc_object_release(input);
        return;
    }
    char *title = TakeMeta(item, vlc_meta_Title);
    if (title == NULL)
        title = input_item_GetTitleFbName(item);
    char *artist = TakeMeta(item, vlc_meta_Artist);
    char *album = TakeMeta(item, vlc_meta_Album);
    vlc_object_release(input);
    free(sys->title);
    free(sys->artist);
    free(sys->album);
    sys->title = title;
    sys->artist = artist;
    sys->album = album;
}

static void ClearTrackVisuals(filter_sys_t *sys)
{
    if (sys->cover != NULL)
        CGImageRelease(sys->cover);
    if (sys->background != NULL)
        CGImageRelease(sys->background);
    sys->cover = NULL;
    sys->background = NULL;
    free(sys->title);
    free(sys->artist);
    free(sys->album);
    sys->title = NULL;
    sys->artist = NULL;
    sys->album = NULL;
}

static void LoadLyrics(filter_t *filter, filter_sys_t *sys, const char *uri)
{
    if (sys->uri != NULL && strcmp(sys->uri, uri) == 0)
        return;
    free(sys->uri);
    sys->uri = strdup(uri);
    lyric_doc_clear(&sys->lyrics);
    sys->lyric_status = 0;
    sys->last_logged_index = -2;
    sys->last_frame = 0;
    ClearTrackVisuals(sys);
    LoadTrackInfo(sys);

    char *path = vlc_uri2path(uri);
    if (path == NULL)
    {
        sys->lyric_status = LYRIC_LOAD_IO;
        msg_Warn(filter, "Lyrics: cannot convert URI to local path");
        return;
    }
    sys->lyric_status = lyric_doc_load_audio(&sys->lyrics, path);
    if (sys->lyric_status == LYRIC_LOAD_OK)
        msg_Info(filter, "Lyrics: loaded %zu timed lines from %s",
                 sys->lyrics.count, path);
    else
        msg_Warn(filter, "Lyrics: load result %d for %s",
                 sys->lyric_status, path);
    artwork_t artwork = { 0 };
    if (artwork_load(path, &artwork) == 0)
    {
        CoverImagesCreate(artwork.data, artwork.size,
                          &sys->cover, &sys->background);
        artwork_clear(&artwork);
    }
    free(path);
}

static void SaveSnapshot(filter_sys_t *sys, CGContextRef context, double position)
{
    if (sys->snapshot_saved)
        return;
    const char *path = getenv("LYRICSVIZ_SNAPSHOT");
    if (path == NULL || path[0] == '\0')
        return;
    const char *after = getenv("LYRICSVIZ_SNAPSHOT_AFTER");
    double minimum = after != NULL ? strtod(after, NULL) : 0.0;
    if (position + 0.0001 < minimum)
        return;

    CGImageRef image = CGBitmapContextCreateImage(context);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)path, strlen(path), false);
    CGImageDestinationRef destination = CGImageDestinationCreateWithURL(
        url, CFSTR("public.png"), 1, NULL);
    CGImageDestinationAddImage(destination, image, NULL);
    if (CGImageDestinationFinalize(destination))
    {
        sys->snapshot_saved = true;
        msg_Info(sys->vout, "Lyrics: saved test frame at %.3f seconds", position);
    }
    CFRelease(destination);
    CFRelease(url);
    CGImageRelease(image);
}

static void DrawFrame(filter_t *filter, filter_sys_t *sys)
{
    if (sys->vout == NULL)
        return;
    if (CurrentInputHasVideo(sys->playlist))
    {
        ReleaseVout(filter, sys);
        return;
    }

    char *uri = NULL;
    double position = 0.0;
    double duration = 0.0;
    bool has_media = ReadCurrentPlayback(sys->playlist, &uri, &position, &duration);
    if (has_media)
        LoadLyrics(filter, sys, uri);
    free(uri);
    if (!has_media)
    {
        free(sys->uri);
        sys->uri = NULL;
        lyric_doc_clear(&sys->lyrics);
        sys->lyric_status = 0;
        sys->last_logged_index = -2;
        ClearTrackVisuals(sys);
    }

    sys->position = position;
    sys->duration = duration;

    long index = sys->lyrics.count > 0
               ? lyric_doc_index_at(&sys->lyrics, position) : -1;
    if (index != sys->last_logged_index)
    {
        msg_Info(filter, "Lyrics: position %.3f selects line %ld",
                 position, index);
        sys->last_logged_index = index;
    }
    picture_t *picture = vout_GetPicture(sys->vout);
    if (picture == NULL)
        return;

    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(
        picture->p[0].p_pixels, FRAME_WIDTH, FRAME_HEIGHT, 8,
        picture->p[0].i_pitch, space,
        kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    CGColorSpaceRelease(space);
    if (context == NULL)
    {
        picture_Release(picture);
        return;
    }

    CGContextScaleCTM(context, RENDER_SCALE, RENDER_SCALE);
    render_track_t track = {
        sys->title, sys->artist, sys->album, sys->cover, sys->background
    };
    RenderLyricsFrame(context, DESIGN_WIDTH, DESIGN_HEIGHT, position, duration,
                      &sys->lyrics, &track,
                      StatusMessage(sys, has_media));
    SaveSnapshot(sys, context, position);
    CGContextRelease(context);

    picture->date = mdate() + 100000;
    vout_PutPicture(sys->vout, picture);
}

static block_t *Process(filter_t *filter, block_t *block)
{
    filter_sys_t *sys = filter->p_sys;
    vlc_tick_t now = mdate();
    if (sys->last_frame == 0 || now - sys->last_frame >= FRAME_INTERVAL)
    {
        sys->last_frame = now;
        DrawFrame(filter, sys);
    }
    return block;
}

static int Open(vlc_object_t *object)
{
    filter_t *filter = (filter_t *)object;
    filter_sys_t *sys = calloc(1, sizeof(*sys));
    if (sys == NULL)
        return VLC_ENOMEM;

    filter->p_sys = sys;
    lyric_doc_init(&sys->lyrics);
    sys->last_logged_index = -2;
    sys->playlist = FindPlaylist(filter);
    if (sys->playlist == NULL)
    {
        msg_Warn(filter, "Lyrics: playlist object not found");
        free(sys);
        return VLC_EGENERIC;
    }

    video_format_Init(&sys->format, VLC_CODEC_BGRA);
    sys->format.i_width = sys->format.i_visible_width = FRAME_WIDTH;
    sys->format.i_height = sys->format.i_visible_height = FRAME_HEIGHT;
    sys->format.i_sar_num = sys->format.i_sar_den = 1;
    sys->format.b_color_range_full = true;

    if (!CurrentInputHasVideo(sys->playlist))
    {
        sys->vout = aout_filter_RequestVout(filter, NULL, &sys->format);
        if (sys->vout == NULL)
        {
            msg_Err(filter, "Lyrics: cannot create video output");
            vlc_object_release(sys->playlist);
            video_format_Clean(&sys->format);
            free(sys);
            return VLC_EGENERIC;
        }
    }

    filter->fmt_in.audio.i_format = VLC_CODEC_FL32;
    filter->fmt_out.audio = filter->fmt_in.audio;
    filter->pf_audio_filter = Process;
    if (sys->vout != NULL)
        msg_Info(filter, "Lyrics visualizer loaded");
    else
        msg_Info(filter, "Lyrics: skipping visualization for video input");
    return VLC_SUCCESS;
}

static void Close(vlc_object_t *object)
{
    filter_t *filter = (filter_t *)object;
    filter_sys_t *sys = filter->p_sys;
    ReleaseVout(filter, sys);
    if (sys->playlist != NULL)
        vlc_object_release(sys->playlist);
    lyric_doc_clear(&sys->lyrics);
    free(sys->uri);
    ClearTrackVisuals(sys);
    video_format_Clean(&sys->format);
    free(sys);
}

vlc_module_begin()
    set_shortname("FLAC / MP3 Lyrics")
    set_description("FLAC / MP3 Lyrics")
    set_help("Draw synchronized lyrics embedded in the current FLAC or MP3 file")
    set_category(CAT_AUDIO)
    set_subcategory(SUBCAT_AUDIO_VISUAL)
    set_capability("visualization", 0)
    add_shortcut("flaclyrics")
    set_callbacks(Open, Close)
vlc_module_end()

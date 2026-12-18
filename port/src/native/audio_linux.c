#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>

#include <SDL_timer.h>
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>

void port_osd_note(const char *fmt, ...);

static struct pw_thread_loop *loop;
static struct pw_stream *stream;
static void (*mix)(short *, int);
static atomic_int state;
static Uint64 started;

static void changed(void *data, enum pw_stream_state old, enum pw_stream_state next, const char *error)
{
    (void)data;
    (void)old;
    (void)error;
    atomic_store(&state, next);
}

static void process(void *data)
{
    (void)data;
    struct pw_buffer *buffer = pw_stream_dequeue_buffer(stream);
    if (!buffer)
    {
        return;
    }
    struct spa_data *plane = &buffer->buffer->datas[0];
    uint32_t frames = plane->maxsize / 4;
    if (buffer->requested && buffer->requested < frames)
    {
        frames = (uint32_t)buffer->requested;
    }
    if (!plane->data)
    {
        frames = 0;
    }
    if (frames)
    {
        mix(plane->data, (int)frames);
    }
    plane->chunk->offset = 0;
    plane->chunk->stride = 4;
    plane->chunk->size = frames * 4;
    buffer->size = frames;
    pw_stream_queue_buffer(stream, buffer);
}

static const struct pw_stream_events events = {
    .version = PW_VERSION_STREAM_EVENTS,
    .state_changed = changed,
    .process = process,
};

void port_excl_stop(void)
{
    if (loop)
    {
        pw_thread_loop_stop(loop);
    }
    if (stream)
    {
        pw_stream_destroy(stream);
        stream = NULL;
    }
    if (loop)
    {
        pw_thread_loop_destroy(loop);
        loop = NULL;
    }
}

int port_excl_dead(void)
{
    int current = atomic_load(&state);

    if (current == PW_STREAM_STATE_STREAMING)
    {
        if (started)
        {
            printf("[rewraithed] PipeWire exclusive stream active\n");
            port_osd_note("Audio: PipeWire exclusive");
            started = 0;
        }
        return 0;
    }
    return !started || current == PW_STREAM_STATE_ERROR || SDL_GetTicks64() - started > 1500;
}

int port_excl_start(void (*fill)(short *, int), int rate)
{
    static int initialized;
    if (!initialized)
    {
        pw_init(NULL, NULL);
        initialized = 1;
    }
    loop = pw_thread_loop_new("rewraithed", NULL);
    if (!loop)
    {
        return 0;
    }
    mix = fill;
    atomic_store(&state, PW_STREAM_STATE_CONNECTING);
    stream = pw_stream_new_simple(pw_thread_loop_get_loop(loop), "Rewraithed",
                                  pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Playback",
                                                    PW_KEY_MEDIA_ROLE, "Game", NULL),
                                  &events, NULL);
    uint8_t storage[1024];
    struct spa_pod_builder builder = SPA_POD_BUILDER_INIT(storage, sizeof(storage));
    struct spa_audio_info_raw info = {
        .format = SPA_AUDIO_FORMAT_S16,
        .channels = 2,
        .rate = (uint32_t)rate,
        .position = {SPA_AUDIO_CHANNEL_FL, SPA_AUDIO_CHANNEL_FR},
    };
    const struct spa_pod *format = spa_format_audio_raw_build(&builder, SPA_PARAM_EnumFormat, &info);
    if (!stream ||
        pw_stream_connect(stream, PW_DIRECTION_OUTPUT, PW_ID_ANY,
                          PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_EXCLUSIVE, &format,
                          1) < 0 ||
        pw_thread_loop_start(loop) < 0)
    {
        port_excl_stop();
        return 0;
    }
    started = SDL_GetTicks64();
    return 1;
}

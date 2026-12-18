#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mpeg2dec/mpeg2.h>
#include <mpeg2dec/mpeg2convert.h>

typedef struct
{
    mpeg2dec_t *decoder;
    int width;
    int height;
    int failed;
} MovieDecoder;

void *port_mpeg2_open(int width, int height, char *error, size_t size)
{
    MovieDecoder *movie = calloc(1, sizeof(*movie));
    if (movie == NULL || (movie->decoder = mpeg2_init()) == NULL)
    {
        free(movie);
        snprintf(error, size, "Cannot initialize MPEG-2 decoder");
        return NULL;
    }
    movie->width = width;
    movie->height = height;
    return movie;
}

// The PSS reader keeps the current packet alive until STATE_BUFFER.
int port_mpeg2_feed(void *decoder, const unsigned char *data, size_t size)
{
    MovieDecoder *movie = decoder;
    if (!movie->failed)
    {
        mpeg2_buffer(movie->decoder, (uint8_t *)data, (uint8_t *)data + size);
    }
    return 1;
}

void port_mpeg2_drain(void *decoder)
{
    static const uint8_t end[] = {0, 0, 1, 0xb7};
    port_mpeg2_feed(decoder, end, sizeof(end));
}

int port_mpeg2_picture(void *decoder, unsigned char *rgb)
{
    MovieDecoder *movie = decoder;
    const mpeg2_info_t *info = mpeg2_info(movie->decoder);
    while (!movie->failed)
    {
        mpeg2_state_t state = mpeg2_parse(movie->decoder);
        if (state == STATE_BUFFER)
        {
            return 0;
        }
        if (state == STATE_SEQUENCE || state == STATE_SEQUENCE_MODIFIED)
        {
            if (info->sequence->width != (unsigned)movie->width || info->sequence->height != (unsigned)movie->height ||
                mpeg2_convert(movie->decoder, mpeg2convert_rgb24, NULL) != 0)
            {
                movie->failed = 1;
            }
        }
        if ((state == STATE_SLICE || state == STATE_END || state == STATE_INVALID_END) && info->display_fbuf)
        {
            memcpy(rgb, info->display_fbuf->buf[0], (size_t)movie->width * movie->height * 3);
            return 1;
        }
    }
    return 0;
}

void port_mpeg2_close(void *decoder)
{
    MovieDecoder *movie = decoder;
    if (movie)
    {
        mpeg2_close(movie->decoder);
        free(movie);
    }
}

/*
 * Discord Rich Presence over the local Discord client IPC socket.
 *
 * Everything runs on a thread of its own: every second it asks the game
 * for what to show (port/src/discord_presence.c), and sends it when it
 * changes. If Discord is not running, it tries again every 15 seconds;
 * nothing here ever waits on the game thread or stops it.
 *
 * The application id is REWRAITHED_DISCORD_APP_ID, set in CMakeLists.txt.
 * Image keys are those of the art assets uploaded to that application.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#include <SDL_stdinc.h>
#include <SDL_thread.h>
#include <SDL_timer.h>

#ifndef REWRAITHED_DISCORD_APP_ID
#define REWRAITHED_DISCORD_APP_ID ""
#endif

#ifndef REWRAITHED_VERSION_TEXT
#define REWRAITHED_VERSION_TEXT ""
#endif

/* art asset keys in the Discord application */
/* the large image: the game's icon art in the repository
 * (art/rewraithed_discord.png, a 512-pixel copy of art/Rewraithed_Executable.png
 * by MsULTIMATEMAX), by URL, which Discord shows without an uploaded art asset */
#define DISCORD_IMAGE_LOGO "https://raw.githubusercontent.com/fmil95/rewraithed/main/art/rewraithed_discord.png"
#define DISCORD_IMAGE_MATERIAL "material"
#define DISCORD_IMAGE_SPECTRAL "spectral"

enum
{
    OP_HANDSHAKE = 0,
    OP_FRAME = 1,
    OP_CLOSE = 2,
    OP_PING = 3,
    OP_PONG = 4
};

/* port/src/discord_presence.c: what to show now (realm 0 none, 1 material,
 * 2 spectral) */
void port_discord_snapshot(char *details, size_t detailsSize, char *state, size_t stateSize, int *realm);

static long long start_time;
static int ipc = -1;

static int send_frame(unsigned int op, const char *json);

static int socket_write(const void *data, unsigned int size)
{
    while (size)
    {
        ssize_t n = send(ipc, data, size, MSG_NOSIGNAL);
        if (n <= 0)
        {
            return 0;
        }
        data = (const char *)data + n;
        size -= (unsigned int)n;
    }
    return 1;
}

static void disconnect(void)
{
    close(ipc);
    ipc = -1;
}

static int drain(void)
{
    for (;;)
    {
        unsigned int header[2];
        char body[16384];
        ssize_t n = recv(ipc, header, sizeof(header), MSG_PEEK | MSG_DONTWAIT);
        if (n < 0)
        {
            return errno == EAGAIN || errno == EWOULDBLOCK;
        }
        if (!n)
        {
            return 0;
        }
        if (recv(ipc, header, sizeof(header), MSG_WAITALL) != sizeof(header) || header[0] == OP_CLOSE ||
            header[1] >= sizeof(body))
        {
            return 0;
        }
        if (header[1] && recv(ipc, body, header[1], MSG_WAITALL) != (ssize_t)header[1])
        {
            return 0;
        }
        body[header[1]] = 0;
        if (header[0] == OP_PING && !send_frame(OP_PONG, body))
        {
            return 0;
        }
    }
}

static int connect_discord(void)
{
    const char *dirs[] = {
        getenv("XDG_RUNTIME_DIR"),
        getenv("TMPDIR"),
        getenv("TMP"),
        getenv("TEMP"),
        "/tmp",
    };

    for (size_t d = 0; d < SDL_arraysize(dirs); d++)
    {
        if (!dirs[d] || !*dirs[d])
        {
            continue;
        }
        for (int i = 0; i < 10; i++)
        {
            struct sockaddr_un addr = {.sun_family = AF_UNIX};
            if (snprintf(addr.sun_path, sizeof(addr.sun_path), "%s/discord-ipc-%d", dirs[d], i) >=
                (int)sizeof(addr.sun_path))
            {
                continue;
            }
            ipc = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
            if (ipc < 0)
            {
                return 0;
            }
            struct timeval timeout = {.tv_sec = 2, .tv_usec = 0};
            setsockopt(ipc, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
            setsockopt(ipc, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
            if (connect(ipc, (struct sockaddr *)&addr, sizeof(addr)) == 0 &&
                send_frame(OP_HANDSHAKE, "{\"v\":1,\"client_id\":\"" REWRAITHED_DISCORD_APP_ID "\"}"))
            {
                return 1;
            }
            disconnect();
        }
    }
    return 0;
}

static int send_frame(unsigned int op, const char *json)
{
    unsigned int header[2] = {op, (unsigned int)strlen(json)};

    return socket_write(header, sizeof(header)) && socket_write(json, header[1]);
}

static void json_text(char *out, size_t size, const char *in)
{
    size_t n = 0;
    int chars = 0;

    while ((*in != '\0') && (chars < 127) && (n + 7 < size))
    {
        unsigned char c = (unsigned char)*in++;

        if ((c == '"') || (c == '\\'))
        {
            out[n++] = '\\';
            out[n++] = (char)c;
        }
        else if (c < 0x20)
        {
            snprintf(out + n, size - n, "\\u%04x", c);
            n += 6;
        }
        else
        {
            out[n++] = (char)c;
        }

        chars++;
    }

    out[n] = '\0';
}

static int send_activity(const char *details, const char *state, int realm)
{
    static unsigned int nonce;
    char json[1024];
    char escapedDetails[300];
    char escapedState[300];
    char assets[256];

    json_text(escapedDetails, sizeof(escapedDetails), details);
    json_text(escapedState, sizeof(escapedState), state);

    snprintf(assets, sizeof(assets),
             "\"large_image\":\"" DISCORD_IMAGE_LOGO "\",\"large_text\":\"Rewraithed " REWRAITHED_VERSION_TEXT "\"%s",
             (realm == 1)   ? ",\"small_image\":\"" DISCORD_IMAGE_MATERIAL "\",\"small_text\":\"Material Realm\""
             : (realm == 2) ? ",\"small_image\":\"" DISCORD_IMAGE_SPECTRAL "\",\"small_text\":\"Spectral Realm\""
                            : "");

    /* Discord requires at least two characters for each text field. */
    int showDetails = strlen(escapedDetails) >= 2;
    int showState = strlen(escapedState) >= 2;

    snprintf(json, sizeof(json),
             "{\"cmd\":\"SET_ACTIVITY\",\"nonce\":\"%u\",\"args\":{\"pid\":%lu,\"activity\":{"
             "%s%s%s%s%s%s"
             "\"timestamps\":{\"start\":%lld},\"assets\":{%s}}}}",
             ++nonce, (unsigned long)getpid(),
             showDetails ? "\"details\":\"" : "", showDetails ? escapedDetails : "", showDetails ? "\"," : "",
             showState ? "\"state\":\"" : "", showState ? escapedState : "", showState ? "\"," : "",
             start_time, assets);

    return send_frame(OP_FRAME, json);
}

static int discord_wait_before_retry(unsigned int now, unsigned int lastTry, int tried)
{
    return tried && (now - lastTry < 15000);
}

static int discord_main(void *unused)
{
    char sentDetails[128] = "";
    char sentState[128] = "";
    int sentRealm = -1;
    unsigned int lastTry = 0;
    int tried = 0;

    (void)unused;

    for (;;)
    {
        char details[128];
        char state[128];
        int realm = 0;

        if (ipc < 0)
        {
            if (discord_wait_before_retry(SDL_GetTicks(), lastTry, tried))
            {
                SDL_Delay(1000);
                continue;
            }

            tried = 1;
            lastTry = SDL_GetTicks();

            if (!connect_discord())
            {
                continue;
            }

            sentRealm = -1; /* send the activity again */
        }

        if (!drain())
        {
            disconnect();
            continue;
        }

        port_discord_snapshot(details, sizeof(details), state, sizeof(state), &realm);

        if ((realm != sentRealm) || (strcmp(details, sentDetails) != 0) || (strcmp(state, sentState) != 0))
        {
            if (!send_activity(details, state, realm))
            {
                disconnect();
                continue;
            }

            snprintf(sentDetails, sizeof(sentDetails), "%s", details);
            snprintf(sentState, sizeof(sentState), "%s", state);
            sentRealm = realm;
        }

        SDL_Delay(1000);
    }
    return 0;
}

/* Starts the presence thread. Closing the game closes the socket, and
 * Discord clears the activity by itself. */
void port_discord_start(void)
{
    if (REWRAITHED_DISCORD_APP_ID[0] == '\0')
    {
        printf("[rewraithed] Discord Rich Presence: no application id in this build\n");
        return;
    }

    start_time = (long long)time(NULL);
    SDL_Thread *thread = SDL_CreateThread(discord_main, "discord", NULL);
    if (thread != NULL)
    {
        SDL_DetachThread(thread);
    }
}

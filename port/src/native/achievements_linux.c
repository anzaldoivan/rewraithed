/*
 * The RetroAchievements client (rcheevos' rc_client) and its server calls
 * (libcurl multi). What it reads and when it is on: port/src/achievements.c.
 *
 * Casual mode only: hardcore unlocks are not offered for ports. The login is
 * the token the launcher got from the server; this side never sees a
 * password. The native transport delivers its response to the client on
 * the game thread at the next frame.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <curl/curl.h>

#include "rc_client.h"
#include "rhash/md5.h"

#ifndef REWRAITHED_VERSION_TEXT
#define REWRAITHED_VERSION_TEXT "0"
#endif

unsigned int port_ra_read(unsigned int address, unsigned char *buffer, unsigned int count); /* achievements.c */
void port_osd_note(const char *fmt, ...);                                                   /* osd.c */
void port_achievements_unlock_sound(void);                                                  /* achievements.c */

typedef struct RaTransfer
{
    struct RaTransfer *next;
    CURL *easy;
    char *body;
    size_t length;
    rc_client_server_callback_t callback;
    void *data;
} RaTransfer;

static rc_client_t *ra_client;
static char ra_user_agent[128];
static CURLM *multi;
static RaTransfer *pending;

static size_t receive_body(char *bytes, size_t size, size_t count, void *arg)
{
    RaTransfer *call = arg;
    size_t n = size * count;
    if (n > 16777216 - call->length)
    {
        return 0;
    }
    char *body = realloc(call->body, call->length + n + 1);
    if (!body)
    {
        return 0;
    }
    call->body = body;
    memcpy(body + call->length, bytes, n);
    call->length += n;
    body[call->length] = 0;
    return n;
}

static void ra_finish(RaTransfer *call, int status)
{
    /* A callback can enqueue another transfer, so detach this one first. */
    RaTransfer **at = &pending;
    while (*at != call)
    {
        at = &(*at)->next;
    }
    *at = call->next;
    curl_multi_remove_handle(multi, call->easy);
    curl_easy_cleanup(call->easy);
    rc_api_server_response_t response = {
        .http_status_code = status,
        .body = call->body ? call->body : "",
        .body_length = call->length,
    };
    call->callback(&response, call->data);
    free(call->body);
    free(call);
}

static void ra_cancel(void)
{
    if (!multi)
    {
        return;
    }
    while (pending)
    {
        ra_finish(pending, RC_API_SERVER_RESPONSE_CLIENT_ERROR);
    }
    curl_multi_cleanup(multi);
    multi = NULL;
}

static void RC_CCONV ra_server_call(const rc_api_request_t *request, rc_client_server_callback_t callback, void *data,
                                    rc_client_t *client)
{
    (void)client;
    RaTransfer *call = calloc(1, sizeof(*call));
    if (call && (call->easy = curl_easy_init()))
    {
        CURL *easy = call->easy;
        call->callback = callback;
        call->data = data;
        if (!curl_easy_setopt(easy, CURLOPT_URL, request->url) &&
            !curl_easy_setopt(easy, CURLOPT_PROTOCOLS_STR, "https") &&
            !curl_easy_setopt(easy, CURLOPT_USERAGENT, ra_user_agent) &&
            !curl_easy_setopt(easy, CURLOPT_TIMEOUT, 30L) &&
            !curl_easy_setopt(easy, CURLOPT_PRIVATE, call) &&
            !curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, receive_body) &&
            !curl_easy_setopt(easy, CURLOPT_WRITEDATA, call) &&
            (!request->post_data || !curl_easy_setopt(easy, CURLOPT_COPYPOSTFIELDS, request->post_data)) &&
            curl_multi_add_handle(multi, easy) == CURLM_OK)
        {
            call->next = pending;
            pending = call;
            return;
        }
        curl_easy_cleanup(easy);
    }
    free(call);
    rc_api_server_response_t response = {
        .http_status_code = RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR,
    };
    callback(&response, data);
}

static void ra_deliver(void)
{
    int count;
    CURLMsg *msg;
    if (!multi)
    {
        return;
    }
    curl_multi_perform(multi, &count);
    while ((msg = curl_multi_info_read(multi, &count)))
    {
        if (msg->msg != CURLMSG_DONE)
        {
            continue;
        }
        RaTransfer *call = NULL;
        long status = 0;
        curl_easy_getinfo(msg->easy_handle, CURLINFO_PRIVATE, &call);
        curl_easy_getinfo(msg->easy_handle, CURLINFO_RESPONSE_CODE, &status);
        ra_finish(call, msg->data.result == CURLE_OK ? (int)status : RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR);
    }
}

static uint32_t RC_CCONV ra_read_memory(uint32_t address, uint8_t *buffer, uint32_t count, rc_client_t *client)
{
    (void)client;
    return port_ra_read(address, buffer, count);
}

static void RC_CCONV ra_log(const char *message, const rc_client_t *client)
{
    (void)client;
    printf("[rewraithed] RetroAchievements: %s\n", message);
}

static void RC_CCONV ra_event(const rc_client_event_t *event, rc_client_t *client)
{
    (void)client;

    switch (event->type)
    {
    case RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED:
        port_osd_note("Achievement: %s", event->achievement->title);
        port_achievements_unlock_sound();
        break;
    case RC_CLIENT_EVENT_GAME_COMPLETED:
        port_osd_note("Every achievement earned");
        break;
    case RC_CLIENT_EVENT_SERVER_ERROR:
        printf("[rewraithed] RetroAchievements: server request failed\n");
        break;
    case RC_CLIENT_EVENT_DISCONNECTED:
        port_osd_note("RetroAchievements: unlocks pending, offline");
        break;
    case RC_CLIENT_EVENT_RECONNECTED:
        port_osd_note("RetroAchievements: unlocks sent");
        break;
    default:
        break;
    }
}

static void RC_CCONV ra_game_loaded(int result, const char *error, rc_client_t *client, void *userdata)
{
    rc_client_user_game_summary_t summary;

    (void)error;
    (void)userdata;

    if (result != RC_OK)
    {
        printf("[rewraithed] RetroAchievements: no set loaded (%d)\n", result);
        port_osd_note("RetroAchievements: no set loaded");
        return;
    }

    rc_client_get_user_game_summary(client, &summary);
    port_osd_note("RetroAchievements: %u of %u earned (casual)", summary.num_unlocked_achievements,
                  summary.num_core_achievements);
}

static char ra_hash[33];

static void RC_CCONV ra_logged_in(int result, const char *error, rc_client_t *client, void *userdata)
{
    (void)error;
    (void)userdata;

    if (result != RC_OK)
    {
        printf("[rewraithed] RetroAchievements: login failed (%d)\n", result);
        port_osd_note("RetroAchievements: login failed");
        return;
    }

    rc_client_begin_load_game(client, ra_hash, ra_game_loaded, NULL);
}

/* The version as numbers, as RetroAchievements asks of a User-Agent:
 * "0.99s" is 0.99.19 (Beta 19, the letter's place in the alphabet). */
static void ra_version(char *out, size_t size)
{
    const char *v = REWRAITHED_VERSION_TEXT;
    size_t n = strlen(v);

    if ((n > 0) && (v[n - 1] >= 'a') && (v[n - 1] <= 'z'))
    {
        snprintf(out, size, "%.*s.%d", (int)(n - 1), v, v[n - 1] - 'a' + 1);
    }
    else
    {
        snprintf(out, size, "%s", v);
    }
}

/* RetroAchievements' PlayStation hash: MD5 of the boot executable's name
 * (no ";1") and the executable as far as its header says it reaches */
static void ra_hash_exe(const char *name, const unsigned char *exe, unsigned int size)
{
    md5_state_t md5;
    md5_byte_t digest[16];
    unsigned int length = size;
    int i;

    if ((size >= 32) && (memcmp(exe, "PS-X EXE", 8) == 0))
    {
        length = (exe[28] | (exe[29] << 8) | (exe[30] << 16) | ((unsigned int)exe[31] << 24)) + 2048;

        if (length > size)
        {
            length = size;
        }
    }

    md5_init(&md5);
    md5_append(&md5, (const md5_byte_t *)name, (int)strlen(name));
    md5_append(&md5, exe, (int)length);
    md5_finish(&md5, digest);

    for (i = 0; i < 16; i++)
    {
        snprintf(ra_hash + i * 2, 3, "%02x", digest[i]);
    }
}

int port_ra_start(const char *user, const char *token, const char *exeName, const unsigned char *exe,
                  unsigned int exeSize)
{
    char version[32];
    char clause[64];

    multi = curl_multi_init();
    if (multi == NULL)
    {
        return 0;
    }
    ra_client = rc_client_create(ra_read_memory, ra_server_call);

    if (ra_client == NULL)
    {
        ra_cancel();
        return 0;
    }

    atexit(ra_cancel);
    ra_version(version, sizeof(version));
    rc_client_get_user_agent_clause(ra_client, clause, sizeof(clause));
    snprintf(ra_user_agent, sizeof(ra_user_agent), "Rewraithed/%s (%s) %s", version, "Linux", clause);
    rc_client_set_event_handler(ra_client, ra_event);
    rc_client_set_hardcore_enabled(ra_client, 0);
    rc_client_set_unofficial_enabled(ra_client, 0);

    ra_hash_exe(exeName, exe, exeSize);
    printf("[rewraithed] RetroAchievements: %s, disc %s\n", ra_user_agent, ra_hash);

    rc_client_begin_login_with_token(ra_client, user, token, ra_logged_in, NULL);
    return 1;
}

void port_ra_frame(int checks)
{
    if (ra_client == NULL)
    {
        return;
    }

    ra_deliver();

    while (checks-- > 0)
    {
        rc_client_do_frame(ra_client);
    }
}

/* off for the rest of the session (a cheat code): the set is let go; calls
 * already sent finish on their own and their answers are dropped */
void port_ra_stop(void)
{
    if (ra_client == NULL)
    {
        return;
    }

    ra_deliver();
    rc_client_unload_game(ra_client);
    ra_cancel();
}

/*
 * -uncut: the level builders that run at start-up write scenes into copies
 * of the disc's units. This file has their shared parts. They are the words of
 * a script, the events of a level image and scenes from the player's disc. They
 * are also intros with their paths, and a unit's sounds.
 *
 * The game's script code reads the words (EVENT.c, EVENT_ParseOpcode).
 * SPLINE.c reads the paths (_SplineS2Pos). The sound code reads the .snf
 * files with their .smf files (AADSFX.c).
 *
 * Called from the level builders.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "uncut_script.h"

/* Level and Event fields */
#define SFXMKR_SIZE     0x24
#define EVENT_SIZE      0x1C
#define OBJECT_SIZE     0x14    /* EventInstanceObject, the largest */

#define SUBLIST         30      /* a script word with an operand */

/* --- script words --- */

/* The data words after an attribute (EVENT.c, MoveCodeStreamExtra), for the
 * attributes of the scripts that this file reads and writes. */
static int attr_data(int attr)
{
    switch (attr)
    {
    case ATTR_VARIABLE:
    case ATTR_TIMER:
    case ATTR_SOUND:
    case ATTR_MOVEZSNAP:
    case ATTR_WATERMOVEZSNAP:
        return 1;
    case ATTR_SCREENWIPE:
    case ATTR_SHAKE:
    case ATTR_MOVEZ:
    case ATTR_WATERMOVEZ:
    case ATTR_SET_VOLUME:
    case ATTR_SET_PITCH:
        return 2;
    case ATTR_BOX:
        return 3;
    case ATTR_PAD_SHOCK:
        return 4;
    }

    return 0;
}

/* the word after the token at `i`: one word, with its operand and data */
static int token_end(const short *w, int n, int i)
{
    int op = w[i++];

    if ((op == 1) || (op == 12) || (op == SUBLIST))
    {
        i++;
    }
    else if ((op == 2) && (i < n))
    {
        i += 1 + attr_data(w[i]);
    }

    return (i < n) ? i : n;
}

/* the word after the statement at `i`, or -1 for no statement */
int statement_end(const short *w, int n, int i)
{
    int last = 0;

    if (i < 0)
    {
        return -1;
    }

    while ((i < n) && !last)
    {
        last = (w[i] == END);
        i = token_end(w, n, i);
    }

    return i;
}

/* the first statement at or after `from` that starts with `pattern`, or -1 */
int find_statement(const short *w, int n, int from, const short *pattern, int length)
{
    int i, k;

    for (i = from; (i >= 0) && (i < n); i = statement_end(w, n, i))
    {
        for (k = 0; (k < length) && (i + k < n) && ((pattern[k] == ANY) || (pattern[k] == w[i + k])); k++)
        {
        }

        if (k == length)
        {
            return i;
        }
    }

    return -1;
}

/* --- events of a level image --- */

/* the words of a ScriptPCode: malloc'd, or NULL */
short *script_words(Drm *d, long code, int *n)
{
    long data = ptr(d, code + 4);
    short *w;
    int i;

    *n = g16(d, code) & 0xFFFF;
    w = (short *)malloc((size_t)(*n + 1) * sizeof(short));    /* one more: copy_scene (uncut_kain2.c) writes after a pattern */

    if ((code == 0) || (data == 0) || (w == NULL))
    {
        free(w);
        return NULL;
    }

    for (i = 0; i < *n; i++)
    {
        w[i] = (short)g16(d, data + i * 2);
    }

    return w;
}

long find_event(Drm *d, int number)
{
    long list = ptr(d, L_EVENTS), n = (list != 0) ? g32(d, list) : 0, i;

    for (i = 0; i < n; i++)
    {
        long ev = ptr(d, list + 4 + i * 4);

        if ((ev != 0) && (g16(d, ev) == number))
        {
            return ev;
        }
    }

    return 0;
}

/* a new event with no objects and no actions */
long add_event(Drm *d, int number)
{
    long list = ptr(d, L_EVENTS), n = (list != 0) ? g32(d, list) : 0, ev = append(d, EVENT_SIZE), events = append(d, 4 + (n + 1) * 4), i;

    if (d->bad)
    {
        return 0;
    }

    p16(d, ev, number);
    p32(d, events, n + 1);

    for (i = 0; i <= n; i++)
    {
        p32(d, events + 4 + i * 4, (i < n) ? ptr(d, list + 4 + i * 4) : ev);
        add_reloc(d, events + 4 + i * 4);
    }

    p32(d, L_EVENTS, events);
    add_reloc(d, L_EVENTS);

    return ev;
}

/* The index of an object in the event's list. A missing object joins the
 * list. An instance is known by its UniqueID, the others by their number. */
int event_object(Drm *d, long ev, int type, int number, long unit, long id)
{
    long list = ptr(d, ev + E_OBJECTS), ob, newList;
    int n = g16(d, ev + 2), i;

    for (i = 0; i < n; i++)
    {
        ob = ptr(d, list + i * 4);

        if ((g16(d, ob) == type) && (g32(d, ob + 4) == unit) &&
            ((type == EVENT_ID_INSTANCE) ? (g32(d, ob + 8) == id) : (g16(d, ob + 2) == number)))
        {
            return i;
        }
    }

    ob = append(d, OBJECT_SIZE);
    newList = append(d, (long)(n + 1) * 4);

    if (d->bad)
    {
        return 0;
    }

    p16(d, ob, type);
    p16(d, ob + 2, number);
    p32(d, ob + 4, unit);
    p32(d, ob + 8, id);

    /* EVENT_UpdatePuzzlePointers moves each pointer of each list one time,
     * so events share no list */
    for (i = 0; i <= n; i++)
    {
        p32(d, newList + i * 4, (i < n) ? ptr(d, list + i * 4) : ob);
        add_reloc(d, newList + i * 4);
    }

    p32(d, ev + E_OBJECTS, newList);
    add_reloc(d, ev + E_OBJECTS);
    p16(d, ev + 2, n + 1);

    return n;
}

int move_event_objects(Drm *d, int type, long from, long to, int *others)
{
    long events = ptr(d, L_EVENTS), n = (events != 0) ? g32(d, events) : 0, i, k;
    int moved = 0;

    *others = 0;

    for (i = 0; (i < n) && !d->bad; i++)
    {
        long ev = ptr(d, events + 4 + i * 4);

        for (k = 0; k < g16(d, ev + 2); k++)
        {
            long ob = ptr(d, ptr(d, ev + E_OBJECTS) + k * 4);

            if ((g16(d, ob) == type) && (g32(d, ob + 4) == from))
            {
                p32(d, ob + 4, to);
                moved++;
            }
            else
            {
                (*others)++;
            }
        }
    }

    return moved;
}

/* `n` words of `w` to `out`, where object `k` becomes object `index[k]`
 * (NULL: each object keeps its number) */
void copy_words(short *out, const short *w, int n, const int *index)
{
    int i, k, next;

    for (i = 0; i < n; i = next)
    {
        next = token_end(w, n, i);

        for (k = i; k < next; k++)
        {
            out[k] = ((index != NULL) && (w[i] == 1) && (k == i + 1)) ? (short)index[w[k]] : w[k];
        }
    }
}

int objects_fit(const short *w, int n, int count)
{
    int i;

    for (i = 0; i < n; i = token_end(w, n, i))
    {
        if ((w[i] == 1) && (i + 1 < n) && ((w[i + 1] < 0) || (w[i + 1] >= count)))
        {
            return 0;
        }
    }

    return 1;
}

/* a new ScriptPCode of `w`, with its objects as copy_words has them */
static long new_script(Drm *d, const short *w, int n, const int *index)
{
    long code = append(d, 8), data = append(d, (long)n * 2);
    short *bound = (short *)malloc((size_t)(n + 1) * sizeof(short));
    int i;

    if (d->bad || (bound == NULL))
    {
        free(bound);
        d->bad = 1;
        return 0;
    }

    p16(d, code, n);
    p32(d, code + 4, data);
    add_reloc(d, code + 4);
    copy_words(bound, w, n, index);

    for (i = 0; i < n; i++)
    {
        p16(d, data + i * 2, bound[i]);
    }

    free(bound);

    return code;
}

/* One more action for the event, with its condition (NULL for none).
 * `index` is as in copy_words. */
void add_action(Drm *d, long ev, const short *condition, int conditionWords, const short *action,
                int actionWords, const int *index)
{
    int n = d->body[ev + 4], i;
    long field;

    for (field = E_CONDITIONS; (field <= E_ACTIONS) && !d->bad; field += 4)
    {
        long list = ptr(d, ev + field), newList = append(d, (long)(n + 1) * 4), code = 0;

        if (field == E_ACTIONS)
        {
            code = new_script(d, action, actionWords, index);
        }
        else if (condition != NULL)
        {
            code = new_script(d, condition, conditionWords, index);
        }

        for (i = 0; (i <= n) && !d->bad; i++)
        {
            long entry = (i == n) ? code : (list != 0) ? ptr(d, list + i * 4) : 0;

            if (entry != 0)
            {
                p32(d, newList + i * 4, entry);
                add_reloc(d, newList + i * 4);
            }
        }

        p32(d, ev + field, newList);
        add_reloc(d, ev + field);
    }

    d->body[ev + 4] = (unsigned char)(n + 1);
}

void set_script(Drm *d, long ev, long field, int action, const short *w, int words)
{
    long code = new_script(d, w, words, NULL);

    p32(d, ptr(d, ev + field) + action * 4, code);
}

/* the intro `name` with number `num`, or 0 */
long find_intro(Drm *d, const char *name, int num)
{
    long t = g32(d, 0), intros = ptr(d, t + 0x0C), count = g32(d, t + 0x08), i;

    for (i = 0; (i < count) && (i < d->size / INTRO_SIZE); i++)
    {
        long it = intros + i * INTRO_SIZE;

        if ((it > 0) && (it <= d->size - INTRO_SIZE) && (strncmp((const char *)d->body + it, name, 16) == 0) && (g32(d, it + 0x10) == num))
        {
            return it;
        }
    }

    return 0;
}

/* --- scenes from the disc --- */

#define MAX_OBJECTS     64
#define MORE_WORDS      64      /* room for the statements that join a scene */

/* the words of a script of the disc room's event, with the objects here */
short *disc_words(Drm *disc, int number, long field, int action, const Part *part, int parts, const int *index, int *n)
{
    long ev = find_event(disc, number), objects = ptr(disc, ev + E_OBJECTS), unit = g32(disc, L_UNIT_ID), marker = reward_marker(disc);
    int count = (ev != 0) ? g16(disc, ev + 2) : 0, map[MAX_OBJECTS], i, k;
    short *w, *out;

    if ((ev == 0) || (count > MAX_OBJECTS) || (action >= disc->body[ev + 4]) ||
        ((w = script_words(disc, ptr(disc, ptr(disc, ev + field) + action * 4), n)) == NULL))
    {
        return NULL;
    }

    for (i = 0; i < count; i++)
    {
        long ob = ptr(disc, objects + i * 4), id = g32(disc, ob + 8), it = intro_of(disc, id);

        map[i] = NO_PART;

        for (k = 0; k < parts; k++)
        {
            if ((g16(disc, ob) == part[k].type) && (g32(disc, ob + 4) == ((part[k].unit != 0) ? part[k].unit : unit)) &&
                ((part[k].name != NULL) ? ((it != 0) && (it == find_intro(disc, part[k].name, part[k].num))) :
                    (part[k].type == EVENT_ID_INSTANCE) ? (id == marker) : (g16(disc, ob + 2) == part[k].num)))
            {
                map[i] = index[part[k].object];
            }
        }
    }

    out = objects_fit(w, *n, count) ? (short *)malloc((size_t)(*n + MORE_WORDS) * sizeof(*out)) : NULL;

    if (out != NULL)
    {
        copy_words(out, w, *n, map);
    }

    free(w);

    return out;
}

/* `count` words in place of those from `from` to `to`: the new length, or -1
 * if one of the two was not found */
int replace_words(short *w, int n, int from, int to, const short *with, int count)
{
    if ((from < 0) || (to < from))
    {
        return -1;
    }

    memmove(w + from + count, w + to, (size_t)(n - to) * sizeof(*w));
    memcpy(w + from, with, (size_t)count * sizeof(*w));

    return n - (to - from) + count;
}

int edit_words(short *w, int n, const Edit *edit, int edits)
{
    int at = 0, from, to, i;

    for (i = 0; (i < edits) && (n >= 0); i++, at = to)
    {
        from = find_statement(w, n, at, edit[i].from, edit[i].fromWords);
        to = statement_end(w, n, from);

        if (edit[i].to != NULL)
        {
            to = find_statement(w, n, to, edit[i].to, edit[i].toWords);
        }

        if (to < 0)
        {
            return -1;
        }

        if (edit[i].withWords >= 0)
        {
            n = replace_words(w, n, from, to, (edit[i].with != NULL) ? edit[i].with : w, edit[i].withWords);
            to = from + edit[i].withWords;
        }
    }

    return n;
}

/* the scene joins the event: 1, or 0 if it is not as expected */
int add_scene(Drm *d, long ev, const short *condition, int conditionWords, const short *w, int n)
{
    int i, whole = (w != NULL) && (n > 0);

    for (i = 0; whole && (i < conditionWords + n); i++)
    {
        whole = (((i < n) ? w[i] : condition[i - n]) != NO_PART);
    }

    if (whole)
    {
        add_action(d, ev, condition, conditionWords, w, n, NULL);
    }

    return whole;
}

int add_disc_scene(Drm *d, long ev, Drm *disc, int number, int action, const Part *part, int parts, const int *index,
                   const Edit *edit, int edits)
{
    int n = 0, m = 0, added;
    short *condition = disc_words(disc, number, E_CONDITIONS, action, part, parts, index, &m);
    short *w = disc_words(disc, number, E_ACTIONS, action, part, parts, index, &n);

    n = (w != NULL) ? edit_words(w, n, edit, edits) : 0;
    added = (condition != NULL) && add_scene(d, ev, condition, m, w, n);
    free(condition);
    free(w);

    return added;
}

/* the word of statement `k` of a script (0 is its DO), or -1 */
static int statement_at(const short *w, int n, int k)
{
    int i = 0;

    while ((k-- > 0) && (i >= 0) && (i < n))
    {
        i = statement_end(w, n, i);
    }

    return ((i >= 0) && (i < n)) ? i : -1;
}

/* 1 if the statement at `i` (-1 for none) has the attribute */
static int statement_has(const short *w, int n, int i, int attr)
{
    int end = statement_end(w, n, i);

    for (; (i >= 0) && (i < end); i = token_end(w, n, i))
    {
        if ((w[i] == 2) && (i + 1 < end) && (w[i + 1] == attr))
        {
            return 1;
        }
    }

    return 0;
}

/* one more action for the event, made of the pieces: 1, or 0 */
int add_pieces(Drm *d, long ev, const short *w, int n, const Piece *piece, int pieces, const int *index)
{
    int size = n, out = 0, i, ok;
    short *scene;

    for (i = 0; i < pieces; i++)
    {
        size += piece[i].count;
    }

    scene = (short *)malloc((size_t)size * sizeof(*scene));
    ok = (w != NULL) && (scene != NULL);

    for (i = 0; (i < pieces) && ok; i++)
    {
        copy_words(scene + out, piece[i].own, piece[i].count, index);
        out += piece[i].count;

        if (piece[i].last != 0)
        {
            int from = statement_at(w, n, piece[i].first), last = statement_at(w, n, piece[i].last);

            ok = statement_has(w, n, from, piece[i].firstAttr) && statement_has(w, n, last, piece[i].lastAttr);

            if (ok)
            {
                last = statement_end(w, n, last);
                memcpy(scene + out, w + from, (size_t)(last - from) * sizeof(*scene));
                out += last - from;
            }
        }
    }

    ok = ok && add_scene(d, ev, NULL, 0, scene, out);
    free(scene);

    return ok;
}

/* --- intros and paths --- */

/* a new intro of `name` at `at` */
void put_intro(Drm *d, long it, const char *name, int num, long id, const short at[3])
{
    int i;

    strncpy((char *)d->body + it, name, 15);
    p32(d, it + 0x10, num);
    p32(d, it + 0x14, id);

    for (i = 0; i < 3; i++)
    {
        p16(d, it + 0x20 + i * 2, at[i]);
    }
}

/* A new intro of `name` with a path of `count` keys from `base`: a
 * MultiSpline with a positional Spline of SplineKeys. A key's tangents are
 * those of a Catmull-Rom curve, each for one segment (_SplineS2Pos). */
void put_path(Drm *d, long it, const char *name, int num, long id, const short base[3], const PathKey *key, int count)
{
    long multi = append(d, 0x50), spline = append(d, 8), keys = append(d, (long)count * 0x20);
    short at[3];
    int i, a;

    if (d->bad)
    {
        return;
    }

    for (a = 0; a < 3; a++)
    {
        at[a] = (short)(base[a] + key[0].at[a]);
    }

    put_intro(d, it, name, num, id, at);
    p32(d, it + 0x38, multi);
    add_reloc(d, it + 0x38);
    p32(d, multi, spline);
    add_reloc(d, multi);
    p32(d, spline, keys);
    add_reloc(d, spline);
    p16(d, spline + 4, count);
    d->body[spline + 7] = 1;        /* the flags of each spline on the disc */

    for (i = 0; i < count; i++)
    {
        const PathKey *before = &key[(i > 0) ? i - 1 : 0], *after = &key[(i < count - 1) ? i + 1 : i];
        long k = keys + i * 0x20, in = (i > 0) ? before->frames : 0, span = in + key[i].frames;

        p16(d, k, key[i].frames);

        for (a = 0; a < 3; a++)
        {
            long step = after->at[a] - before->at[a];

            p16(d, k + 2 + a * 2, base[a] + key[i].at[a]);
            p32(d, k + 0x08 + a * 4, step * key[i].frames / span);
            p32(d, k + 0x14 + a * 4, step * in / span);
        }
    }
}

static double turn_angle(const Turn *turn)
{
    return turn->angle * (3.14159265358979 * 2 / 4096);
}

static void turn_place(Drm *d, long off, const Turn *turn, int far)
{
    double c = cos(turn_angle(turn)), s = sin(turn_angle(turn));
    double dx = g16(d, off) - turn->from[0], dy = g16(d, off + 2) - turn->from[1], k = far ? turn->far / sqrt(dx * dx + dy * dy) : 1;

    p16(d, off, turn->to[0] + (int)floor((dx * c - dy * s) * k + 0.5));
    p16(d, off + 2, turn->to[1] + (int)floor((dx * s + dy * c) * k + 0.5));
    p16(d, off + 4, turn->to[2] + g16(d, off + 4) - turn->from[2]);
}

static void turn_vector(Drm *d, long off, const Turn *turn)
{
    double c = cos(turn_angle(turn)), s = sin(turn_angle(turn)), x = g32(d, off), y = g32(d, off + 4);

    p32(d, off, (long)floor(x * c - y * s + 0.5));
    p32(d, off + 4, (long)floor(x * s + y * c + 0.5));
}

/* the intro's list of INICommands, which ends with command 0 */
static long copy_data(Drm *d, Drm *s, long from)
{
    long end = from;

    while ((g16(s, end) != 0) && !s->bad)
    {
        if (g16(s, end + 2) < 0)
        {
            s->bad = 1;     /* no list of commands */
            return 0;
        }

        end += 4 + g16(s, end + 2) * 4;
    }

    return copy_in(d, s, from, end + 4 - from);
}

#define ROT_KEY_SIZE    10      /* SplineRotKey */

int copy_intro(Drm *d, long it, Drm *s, long intro, const Turn *turn)
{
    long data = ptr(s, intro + 0x30), multi = ptr(s, intro + 0x38), spline = (multi != 0) ? ptr(s, multi) : 0, at[3], keys;
    long turns = (multi != 0) ? ptr(s, multi + 4) : 0;
    int dx = g16(s, intro + 0x20) - turn->from[0], dy = g16(s, intro + 0x22) - turn->from[1], i;
    int far = (turn->far != 0) && (dx * dx + dy * dy > 2000 * 2000);

    if ((g32(s, intro + 0x3C) != 0) || (intro + INTRO_SIZE > s->size) || d->bad ||
        ((turns != 0) && (turn->angle != 0)) ||
        ((multi != 0) && ((spline == 0) || (g32(s, multi + 8) != 0) || (g32(s, multi + 12) != 0))))
    {
        return 0;
    }

    memcpy(d->body + it, s->body + intro, INTRO_SIZE);
    p32(d, it + 0x30, 0);
    p32(d, it + 0x38, 0);
    turn_place(d, it + 0x20, turn, far);
    p16(d, it + 0x1C, g16(s, intro + 0x1C) + turn->angle);

    if (data != 0)
    {
        p32(d, it + 0x30, copy_data(d, s, data));
        add_reloc(d, it + 0x30);
    }

    if (multi != 0)
    {
        keys = g16(s, spline + 4);
        at[0] = copy_in(d, s, multi, 0x50);
        at[1] = copy_in(d, s, spline, 8);
        at[2] = copy_in(d, s, ptr(s, spline), keys * 0x20);

        for (i = 0; i < 3; i++)
        {
            long field = (i == 0) ? it + 0x38 : at[i - 1];

            p32(d, field, at[i]);
            add_reloc(d, field);
        }

        for (i = 0; (i < keys) && !d->bad; i++)
        {
            turn_place(d, at[2] + i * 0x20 + 2, turn, far);
            turn_vector(d, at[2] + i * 0x20 + 8, turn);
            turn_vector(d, at[2] + i * 0x20 + 20, turn);
        }

        if (turns != 0)
        {
            long copy = copy_in(d, s, turns, 8), turnKeys = copy_in(d, s, ptr(s, turns), g16(s, turns + 4) * ROT_KEY_SIZE);

            p32(d, at[0] + 4, copy);
            add_reloc(d, at[0] + 4);
            p32(d, copy, turnKeys);
            add_reloc(d, copy);
        }
    }

    return !d->bad && !s->bad;
}

void add_plan_marker(Drm *d, const short at[3], int id)
{
    long list = ptr(d, L_PLAN_MARKERS + 4), n = g32(d, L_PLAN_MARKERS), longer = append(d, (n + 1) * 8);
    int k;

    if (d->bad || ((list != 0) && (list + n * 8 > d->size)))
    {
        d->bad = 1;
        return;
    }

    memcpy(d->body + longer, d->body + list, (size_t)((list != 0) ? n : 0) * 8);

    for (k = 0; k < 4; k++)
    {
        p16(d, longer + n * 8 + k * 2, (k < 3) ? at[k] : id);
    }

    p32(d, L_PLAN_MARKERS, n + 1);
    p32(d, L_PLAN_MARKERS + 4, longer);
    add_reloc(d, L_PLAN_MARKERS + 4);
}

/* the intro with the UniqueID `id`, or 0 */
long intro_of(Drm *d, long id)
{
    long t = g32(d, 0), intros = ptr(d, t + 0x0C), count = g32(d, t + 0x08), i;

    for (i = 0; (i < count) && !d->bad; i++)
    {
        if (g32(d, intros + i * INTRO_SIZE + 0x14) == id)
        {
            return intros + i * INTRO_SIZE;
        }
    }

    return 0;
}

/* --- a unit's sounds --- */

#define SNF_COUNT       0x0A    /* AadDynSfxSnfFileHdr.numSfxInFile */
#define SNF_IDS         0x14
#define SMF_COUNT       0x08
#define SMF_RECORDS     0x10
#define SMF_WAVE_SIZE   0x14    /* AadDynSfxAttr.waveSize */
#define SMF_RECORD      0x18    /* AadDynSfxAttr, then the wave */

static long word(const unsigned char *p)
{
    return p[0] | (p[1] << 8);
}

int bank_has(const Bank *bank, int id)
{
    long n = (bank->snfSize >= SNF_IDS) ? word(bank->snf + SNF_COUNT) : 0, i;

    for (i = 0; (i < n) && (SNF_IDS + i * 2 + 2 <= bank->snfSize); i++)
    {
        if (word(bank->snf + SNF_IDS + i * 2) == id)
        {
            return 1;
        }
    }

    return 0;
}

/* sfx `id` of `from` joins `to`: 1, or 0 */
static int bank_add(Bank *to, const Bank *from, int id)
{
    long n = (from->smfSize >= SMF_RECORDS) ? word(from->smf + SMF_COUNT) : 0, at = SMF_RECORDS, size = 0, i;
    unsigned long wave;
    long ids = (to->snfSize >= SNF_IDS) ? word(to->snf + SNF_COUNT) : -1, snfSize = (SNF_IDS + (ids + 2) * 2 + 3) & ~3L;
    unsigned char *snf, *smf;

    for (i = 0; i < n; i++, at += size)
    {
        if (at + SMF_RECORD > from->smfSize)
        {
            return 0;
        }

        wave = (unsigned long)word(from->smf + at + SMF_WAVE_SIZE) | ((unsigned long)word(from->smf + at + SMF_WAVE_SIZE + 2) << 16);

        if (wave > (unsigned long)(from->smfSize - at - SMF_RECORD))
        {
            return 0;
        }

        size = SMF_RECORD + (long)wave;

        if (word(from->smf + at) == id)
        {
            break;
        }
    }

    if ((i == n) || (ids < 0) || (to->smfSize < SMF_RECORDS) ||
        (SNF_IDS + ids * 2 > to->snfSize))
    {
        return 0;
    }

    /* the file ends with one zero ID */
    if ((snf = (unsigned char *)realloc(to->snf, (size_t)snfSize)) == NULL)
    {
        return 0;
    }

    to->snf = snf;
    memset(snf + SNF_IDS + ids * 2, 0, (size_t)(snfSize - SNF_IDS - ids * 2));
    snf[SNF_IDS + ids * 2] = (unsigned char)id;
    snf[SNF_IDS + ids * 2 + 1] = (unsigned char)(id >> 8);
    snf[SNF_COUNT] = (unsigned char)(ids + 1);
    snf[SNF_COUNT + 1] = (unsigned char)((ids + 1) >> 8);
    to->snfSize = snfSize;

    if ((smf = (unsigned char *)realloc(to->smf, (size_t)(to->smfSize + size))) == NULL)
    {
        return 0;
    }

    to->smf = smf;
    memcpy(smf + to->smfSize, from->smf + at, (size_t)size);
    to->smfSize += size;
    n = word(smf + SMF_COUNT) + 1;
    smf[SMF_COUNT] = (unsigned char)n;
    smf[SMF_COUNT + 1] = (unsigned char)(n >> 8);

    return 1;
}

/* An empty bank for bank_add: the two headers of `from`, with no sfx. The
 * game takes a .smf only with the ID of its .snf (AADLIB.c). 1, or 0. */
int bank_seed(Bank *to, const Bank *from)
{
    to->snfSize = SNF_IDS + 4;      /* the file ends with one zero ID */
    to->smfSize = SMF_RECORDS;
    to->snf = (unsigned char *)calloc(1, (size_t)to->snfSize);
    to->smf = (unsigned char *)calloc(1, (size_t)to->smfSize);

    if ((to->snf == NULL) || (to->smf == NULL) || (from->snfSize < SNF_IDS) || (from->smfSize < SMF_RECORDS))
    {
        return 0;
    }

    memcpy(to->snf, from->snf, SNF_IDS);
    memcpy(to->smf, from->smf, SMF_RECORDS);
    to->snf[SNF_COUNT] = to->snf[SNF_COUNT + 1] = 0;
    to->smf[SMF_COUNT] = to->smf[SMF_COUNT + 1] = 0;

    return 1;
}

/* the sound marker of nighta4's reward scene (event -1), the one of its
 * ".SOUND[3] .START": its UniqueID, or 0 */
long reward_marker(Drm *dumah)
{
    static const short first[] = { 1, ANY, ATTR(ATTR_SOUND), 3, ATTR(ATTR_START) };
    long ev = find_event(dumah, -1), marker = 0;
    int n = 0, statement;
    short *w = (ev != 0) ? script_words(dumah, ptr(dumah, ptr(dumah, ev + E_ACTIONS)), &n) : NULL;

    if ((w != NULL) && ((statement = find_statement(w, n, 0, first, COUNT(first))) >= 0))
    {
        marker = g32(dumah, ptr(dumah, ptr(dumah, ev + E_OBJECTS) + w[statement + 1] * 4) + 8);
    }

    free(w);

    return marker;
}

/* The sound marker `marker` of the unit `donor` joins `d` at `at` with the
 * UniqueID `id`. `bank` gets the marker's sfx that only the donor's bank
 * has. 1, or 0. A script waits for a sound that is not loaded (EVENT.c,
 * WaitingToLoadSFX). */
int add_sounds(Drm *d, long id, const short at[3], Drm *donor, long marker, Bank *bank, const Bank *donorBank)
{
    long markers = ptr(donor, L_SOUNDS + 4), from = 0, end, i, to, list;
    long count = g32(d, L_SOUNDS), old = ptr(d, L_SOUNDS + 4);
    int sounds;

    for (i = 0; (marker != 0) && (i < g32(donor, L_SOUNDS)) && !donor->bad; i++)
    {
        if (g32(donor, markers + i * SFXMKR_SIZE + 4) == marker)
        {
            from = ptr(donor, markers + i * SFXMKR_SIZE);
            break;
        }
    }

    /* the marker's sound data (SOUND.c): 0xBE 0xEF, the count, then per
     * sound a header of 18 bytes (type 0) or 14, and its sfx IDs */
    if ((from <= 0) || (from > donor->size - 4) || (donor->body[from] != 0xBE) || (donor->body[from + 1] != 0xEF) ||
        (donorBank->snfSize < SNF_IDS) || (count < 0) ||
        ((count > 0) && ((old <= 0) || (count > (d->size - old) / SFXMKR_SIZE))))
    {
        return 0;
    }

    sounds = donor->body[from + 2];

    for (end = from + 4; sounds > 0; sounds--)
    {
        long ids;

        if (end + 2 > donor->size)
        {
            return 0;
        }

        ids = end + ((donor->body[end] == 0) ? 18 : 14);

        if ((end = ids + donor->body[end + 1] * 2) > donor->size)
        {
            return 0;
        }

        for (; ids < end; ids += 2)
        {
            int sfx = (int)word(donor->body + ids);

            if (!bank_has(bank, sfx) && bank_has(donorBank, sfx) && !bank_add(bank, donorBank, sfx))
            {
                return 0;
            }
        }
    }

    to = append(d, end - from);
    list = append(d, (count + 1) * SFXMKR_SIZE);

    if (d->bad)
    {
        return 0;
    }

    memcpy(d->body + to, donor->body + from, (size_t)(end - from));
    memcpy(d->body + list, d->body + old, (size_t)(count * SFXMKR_SIZE));

    for (i = 0; i < count; i++)
    {
        if (ptr(d, old + i * SFXMKR_SIZE) != 0)
        {
            add_reloc(d, list + i * SFXMKR_SIZE);
        }
    }

    i = list + count * SFXMKR_SIZE;
    p32(d, i, to);
    add_reloc(d, i);
    p32(d, i + 4, id);
    p16(d, i + 0x14, at[0]);
    p16(d, i + 0x16, at[1]);
    p16(d, i + 0x18, at[2]);
    p32(d, L_SOUNDS, count + 1);
    p32(d, L_SOUNDS + 4, list);
    add_reloc(d, L_SOUNDS + 4);

    return !d->bad;
}

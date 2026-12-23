/*
 * -uncut: the script, intro, path and sound helpers of the level builders
 * that run at start-up (uncut_script.c).
 */
#ifndef REWRAITHED_UNCUT_SCRIPT_H
#define REWRAITHED_UNCUT_SCRIPT_H

#include "Game/EXTRA.h"      /* ATTR_*, EVENT_ID_* */

#include "uncut_image.h"    /* Drm */

/* Level and Event fields */
#define L_EVENTS        0xDC    /* PuzzleInstances: a count, then the events */
#define L_PLAN_MARKERS  0xE0    /* a count and a list: x, y, z and the ID */
#define L_SOUNDS        0xE8    /* the count of SFXMkr, then the list */
#define L_UNIT_ID       0xF8
#define E_OBJECTS       0x10
#define E_CONDITIONS    0x14
#define E_ACTIONS       0x18

/* --- script words (EVENT_ParseOpcode) --- */

#define OBJ(o)          1, (o)
#define ATTR(a)         2, (a)
#define END             5
#define SET             3, END
#define AND             4, END
#define IF              6, END
#define ENDIF           7
#define DO              8, END
#define DONE            9
#define NUM(n)          12, (n)
#define PLUS            13
#define LESS            21, END
#define GAME            28
#define PLAYER          29
#define ANY             -1      /* in a pattern: one word of any value */

#define TIMER(n)            GAME, ATTR(ATTR_TIMER), (n), END
#define CAMERA(a)           GAME, ATTR(ATTR_CAMERA), ATTR(a)
#define CAMERA_PATH(o)      CAMERA(ATTR_SMOOTH), NUM(0), SET, CAMERA(ATTR_SPLINE0), OBJ(o), SET
#define CAMERA_TARGET(o)    CAMERA(ATTR_SPLINE1), OBJ(o), SET
#define CAMERA_START        CAMERA(ATTR_MODE), NUM(5), SET
#define CAMERA_ON_RAZIEL(o) CAMERA_PATH(o), CAMERA(ATTR_SETFOCUS), PLAYER, SET, CAMERA_START
#define SOUND(o, n, a)      OBJ(o), ATTR(ATTR_SOUND), (n), ATTR(a)
#define VARIABLE(o, v)      OBJ(o), ATTR(ATTR_VARIABLE), (v)
#define VOICE(n)            GAME, ATTR(ATTR_VOICEPLAY), NUM(n), SET
#define CALL(o)             OBJ(o), ATTR(ATTR_CALL), END
/* a condition: the room is loaded, and variable 0 of the event `ev` is `value`
 * (`compare` is AND) or less (LESS) */
#define LOADED_WITH(signal, ev, value, compare) \
    IF, OBJ(signal), ATTR(ATTR_CROSSED), END, VARIABLE(ev, 0), NUM(value), compare, ENDIF
#define COUNT(w)            ((int)(sizeof(w) / sizeof((w)[0])))

/* a point of a path: the frames to the next point, and the place from the path's base */
typedef struct
{
    short frames;
    short at[3];
} PathKey;

#define STILL(x, y, z)  { { 1, { x, y, z } }, { 0, { x, y, z } } }

/* a unit's sounds: the .snf (the sfx IDs) and the .smf (their waves) */
typedef struct
{
    unsigned char *snf, *smf;
    long snfSize, smfSize;
} Bank;

/* the word after the statement at `i`, or -1 for no statement */
int statement_end(const short *w, int n, int i);

/* the first statement at or after `from` that starts with `pattern`, or -1 */
int find_statement(const short *w, int n, int from, const short *pattern, int length);

/* the words of a ScriptPCode: malloc'd, or NULL */
short *script_words(Drm *d, long code, int *n);

/* the event `number`, or 0 */
long find_event(Drm *d, int number);

/* a new event with no objects and no actions */
long add_event(Drm *d, int number);

/* The index of an object in the event's list. A missing object joins the
 * list. An instance is known by its UniqueID, the others by their number. */
int event_object(Drm *d, long ev, int type, int number, long unit, long id);

/* The unit's events have objects of the kind `type` in the unit `from`. They are
 * in the unit `to` now. Returns how many, and `others` gets the number of the
 * rest. */
int move_event_objects(Drm *d, int type, long from, long to, int *others);

/* One more action for the event, with its condition (NULL for none).
 * `index` is as in copy_words. */
void add_action(Drm *d, long ev, const short *condition, int conditionWords, const short *action,
                int actionWords, const int *index);

/* other words for an action of the event, or for its condition: the list at
 * `field` (E_CONDITIONS or E_ACTIONS) has one now */
void set_script(Drm *d, long ev, long field, int action, const short *w, int words);

/* `n` words of `w` to `out`, where object `k` becomes object `index[k]`
 * (NULL: each object keeps its number) */
void copy_words(short *out, const short *w, int n, const int *index);

/* 1 if each object of the script is one of the first `count` */
int objects_fit(const short *w, int n, int count);

#define NO_PART         0x7FFF  /* in a script: an object that has no part here */

/* an object of a disc room's event, and the object here that takes its part */
typedef struct
{
    int type;                   /* EVENT_ID_* */
    const char *name;           /* the intro of an instance. NULL: the sound marker (reward_marker) */
    short num, object;          /* `num`: of the intro, or of another type of object */
    long unit;                  /* 0: the disc room itself */
} Part;

/* The words of a script of the disc room's event `number`: malloc'd, or NULL.
 * The script is in the list at `field` (E_CONDITIONS or E_ACTIONS). The disc's
 * object that `part[k]` names becomes object `index[part[k].object]`.
 * There is room for some statements more. */
short *disc_words(Drm *disc, int number, long field, int action, const Part *part, int parts, const int *index, int *n);

/* `count` words in place of those from `from` to `to`: the new length, or -1
 * if one of the two was not found */
int replace_words(short *w, int n, int from, int to, const short *with, int count);

/* the scene joins the event, with its condition (NULL for none): 1, or 0 if
 * it is not as expected */
int add_scene(Drm *d, long ev, const short *condition, int conditionWords, const short *w, int n);

/* One change of a scene. The next statement that starts with `from` becomes
 * `with`. If there is a `to`, so do those after it, up to the next one that
 * starts with `to`. KEEP leaves them. The next change looks after them. */
typedef struct
{
    const short *from;
    int fromWords;
    const short *to;
    int toWords;
    const short *with;
    int withWords;
} Edit;

#define KEEP            NULL, -1

/* Makes the changes in their order. Returns the new length, or -1 for a
 * statement that is not there. `w` has room for all of the new words. */
int edit_words(short *w, int n, const Edit *edit, int edits);

/* An action of the disc room's event `number` joins the event with its
 * condition. The objects are as in disc_words, and `edit` has the changes of the
 * action. 1, or 0 */
int add_disc_scene(Drm *d, long ev, Drm *disc, int number, int action, const Part *part, int parts, const int *index,
                   const Edit *edit, int edits);

/* A piece of a scene: words of this port, then a block of the disc's
 * statements, `first` to `last` (statement 0 is the DO). Each of the two has
 * the attribute that is beside it. A `last` of 0 is no block. */
typedef struct
{
    const short *own;
    int count;
    short first, firstAttr, last, lastAttr;
} Piece;

#define OWN(w)          (w), COUNT(w)
#define NO_OWN          NULL, 0

/* One more action for the event, with no condition: the pieces in their
 * order. No statement is in two blocks. `w` has the disc's words with the objects here, and `index` is for
 * the port's words, as in copy_words. 1, or 0 for a scene of the disc that is
 * not as expected. */
int add_pieces(Drm *d, long ev, const short *w, int n, const Piece *piece, int pieces, const int *index);

/* the intro with the UniqueID `id`, or 0 */
long intro_of(Drm *d, long id);

/* the intro `name` with number `num`, or 0 */
long find_intro(Drm *d, const char *name, int num);

/* a new intro of `name` at `at` */
void put_intro(Drm *d, long it, const char *name, int num, long id, const short at[3]);

/* A new intro of `name` with a path of `count` keys from `base`: a
 * MultiSpline with a positional Spline of SplineKeys. A key's tangents are
 * those of a Catmull-Rom curve, each for one segment (_SplineS2Pos). */
void put_path(Drm *d, long it, const char *name, int num, long id, const short base[3], const PathKey *key, int count);

/* a place of another room, here: turned around `from`, which is at `to` */
typedef struct
{
    int from[3], to[3];
    int angle;                  /* of 4096 */
    int far;                    /* what is over 2000 away is put this far away. 0: it keeps its distance */
} Turn;

/* A copy at `it` of an intro of another room, with its data and its path. 1, or
 * 0 for one with a signal or another kind of path. A path that turns the
 * object needs an angle of 0. The copy keeps its UniqueID. */
int copy_intro(Drm *d, long it, Drm *s, long intro, const Turn *turn);

/* a place that monsters go to: they know it by `id`, in their intros' data */
void add_plan_marker(Drm *d, const short at[3], int id);

/* 1 if the bank has sfx `id` */
int bank_has(const Bank *bank, int id);

/* An empty bank for add_sounds: the two headers of `from`, with no sfx. 1, or 0. */
int bank_seed(Bank *to, const Bank *from);

/* the UniqueID of the sound marker of nighta4's reward scene, or 0 */
long reward_marker(Drm *dumah);

/* The sound marker `marker` of the unit `donor` joins `d` at `at` with the
 * UniqueID `id`, and its sfx join `bank`: 1, or 0. */
int add_sounds(Drm *d, long id, const short at[3], Drm *donor, long marker, Bank *bank, const Bank *donorBank);

#endif

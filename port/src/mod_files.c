/*
 * Loose files that replace files in BIGFILE.DAT (wrappers for LOAD3D.c,
 * renamed there to <name>_psx through port/overrides.txt).
 *
 * Every file under <exe folder>\mods is keyed by LOAD_HashName of its game
 * path (mods\kain2\area\under\bin\under1.drm -> \kain2\area\under\bin\under1.drm).
 * A lookup of that hash returns a bigfile entry with the file's own size and
 * checksum and a position past the end of the disc; the emulated CD drive
 * (port/src/cd_drive.c) serves those sectors from the file. The game's
 * loader, checksum test and relocation run unchanged, and the disc image is
 * never modified.
 */
#include "common.h"
#include "Game/LOAD3D.h"
#include "port/cd_drive.h"
#include "uncut_forges.h"
#include "uncut_kain2.h"
#include "uncut_lair_retreat.h"
#include "uncut_lost_music.h"
#include "uncut_monster_clip.h"
#include "uncut_routes.h"
#include "uncut_spirit_cast.h"
#include "uncut_turel_scene.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_MOD_FILES 4096
#define MAX_PATH_LENGTH 260
#define SECTOR_DATA   2048

typedef void (*port_mod_file_cb)(const char *game_path, const char *disk_path, void *ctx);
void port_scan_mods_folder(port_mod_file_cb cb, void *ctx);  /* port/src/native */
void port_scan_folder(const char *folder, port_mod_file_cb cb, void *ctx);
void port_scan_mod_folder(const char *name, port_mod_file_cb cb, void *ctx);

void LOAD_InitCdLoader_psx(char *bigFileName, char *voiceFileName);
BigFileEntry *LOAD_GetBigFileEntryByHash_psx(long hash);

typedef struct ModFile
{
    char path[128];         /* game path, for messages */
    unsigned char *data;    /* padded to whole sectors */
    long length;            /* file length rounded up to 4 bytes */
    int first_lba;          /* virtual sectors [first_lba, first_lba + sectors) */
    int sectors;
    int reported;
    int is_dir;             /* a virtual bigfile directory, not a file */
    char disk[MAX_PATH_LENGTH]; /* an earlier area's file, read when first needed */
    long size;              /* and its length */
    int fallback;           /* an earlier object: only if the disc lacks it */
    BigFileEntry entry;
} ModFile;

static ModFile mod_files[MAX_MOD_FILES];
static int mod_count;
static int mod_next_lba;
static long bigfile_base_lba;

/* New units, from units.txt in the mods folder: lines "<new unit> = <unit>",
 * the second being an existing unit whose bigfile directory the new one
 * copies (its object and sound files). The Lost Levels add 70. */
#define MAX_NEW_UNITS 128
static char new_unit_name[MAX_NEW_UNITS][16];
static char new_unit_source[MAX_NEW_UNITS][16];
static int new_unit_count;

/* The bigfile's directory table, with entries for the new units added */
static unsigned char *patched_header;
static int patched_header_sectors;

static void read_units_txt(const char *disk_path)
{
    FILE *f = fopen(disk_path, "r");
    char line[256];

    if (f == NULL)
    {
        return;
    }

    while (fgets(line, sizeof(line), f) != NULL)
    {
        char a[64], b[64];

        if ((line[0] == '#') || (sscanf(line, " %63[^= \t] = %63s", a, b) != 2))
        {
            continue;
        }

        if (new_unit_count < MAX_NEW_UNITS)
        {
            snprintf(new_unit_name[new_unit_count], 16, "%s", a);
            snprintf(new_unit_source[new_unit_count], 16, "%s", b);
            new_unit_count++;
        }
    }

    fclose(f);
}

/* A file the port makes rather than reads from the mods folder (the
 * prototype assets): served as a mods file. */
static void add_mod_data(const char *game_path, const unsigned char *bytes, long size, const char *from);

static int have_mod_file(const char *game_path)
{
    int i;

    for (i = 0; i < mod_count; i++)
    {
        if (_stricmp(mod_files[i].path, game_path) == 0)
        {
            return 1;
        }
    }

    return 0;
}

/* for the port's own checks (warpgate_hooks.c): 1 if a mods file serves it */
int port_mod_has_file(const char *game_path)
{
    return have_mod_file(game_path);
}

static void add_mod_file(const char *game_path, const char *disk_path, void *ctx)
{
    unsigned char *bytes;
    FILE *f;
    long size;

    (void)ctx;

    if (_stricmp(game_path, "\\units.txt") == 0)
    {
        read_units_txt(disk_path);
        return;
    }

    f = fopen(disk_path, "rb");

    if (f == NULL)
    {
        fprintf(stderr, "[rewraithed] mods: cannot open %s\n", disk_path);
        return;
    }

    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);

    bytes = (unsigned char *)malloc((size_t)(size > 0 ? size : 1));

    if ((bytes == NULL) || (fread(bytes, 1, (size_t)size, f) != (size_t)size))
    {
        fprintf(stderr, "[rewraithed] mods: cannot read %s\n", disk_path);
        fclose(f);
        free(bytes);
        return;
    }

    fclose(f);

    add_mod_data(game_path, bytes, size, disk_path);
    free(bytes);
}

static void add_mod_data(const char *game_path, const unsigned char *bytes, long size, const char *from)
{
    ModFile *m;
    unsigned long sum;
    long i;

    if (mod_count >= MAX_MOD_FILES)
    {
        fprintf(stderr, "[rewraithed] mods: more than %d files, ignoring %s\n", MAX_MOD_FILES, from);
        return;
    }

    m = &mod_files[mod_count];
    memset(m, 0, sizeof(*m));
    snprintf(m->path, sizeof(m->path), "%s", game_path);

    /* LOAD_UpdateCheckSum adds whole words, so the length must be too */
    m->length = (size + 3) & ~3;
    m->sectors = (m->length + SECTOR_DATA - 1) / SECTOR_DATA;
    m->data = calloc((size_t)(m->sectors > 0 ? m->sectors : 1), SECTOR_DATA);

    if (m->data == NULL)
    {
        fprintf(stderr, "[rewraithed] mods: no memory for %s\n", from);
        return;
    }

    memcpy(m->data, bytes, (size_t)size);

    for (sum = 0, i = 0; i < m->length; i += 4)
    {
        sum += (unsigned long)m->data[i] | ((unsigned long)m->data[i + 1] << 8) |
               ((unsigned long)m->data[i + 2] << 16) | ((unsigned long)m->data[i + 3] << 24);
    }

    m->first_lba = mod_next_lba;
    mod_next_lba += m->sectors;

    m->entry.fileHash = LOAD_HashName(m->path);
    m->entry.fileLen = m->length;
    m->entry.checkSumFull = (long)sum;
    /* filePos is relative to BIGFILE.DAT, set once its position is known */

    printf("[rewraithed] mods: %s replaces %s (%ld bytes)\n", from, m->path, size);

    mod_count++;
}

/* `bytes` bytes of BIGFILE.DAT from byte `offset`, straight from the disc. */
static int read_bigfile(long offset, unsigned char *out, long bytes)
{
    unsigned char sector[SECTOR_DATA];
    long done = 0;

    while (done < bytes)
    {
        long pos = offset + done;
        long skip = pos % SECTOR_DATA;
        long n = SECTOR_DATA - skip;

        if (n > bytes - done)
        {
            n = bytes - done;
        }

        if (!port_cd_read_data(bigfile_base_lba + pos / SECTOR_DATA, sector))
        {
            return 0;
        }

        memcpy(out + done, sector + skip, n);
        done += n;
    }

    return 1;
}

static long get32(const unsigned char *p)
{
    return (long)((unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) |
                  ((unsigned long)p[3] << 24));
}

static void put32(unsigned char *p, long v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

/* A new unit (in units.txt) needs a bigfile directory: LOAD_ChangeDirectoryByID
 * stops the game with "Could not read directory hash" for an unknown unit.
 * Each new unit gets a virtual directory listing the files of the unit it
 * copies (still read from the disc, so their names needn't be known) plus
 * every mods file, and the directory table (read once by LOAD_InitCdLoader)
 * gets an entry for it. */
static void build_unit_directories(void)
{
    unsigned char head[8];
    long num_dirs, root_offset, i, k;

    if (new_unit_count == 0 || !read_bigfile(0, head, 8))
    {
        return;
    }

    num_dirs = get32(head);

    {
        unsigned char first[12];

        if (!read_bigfile(4, first, 8))
        {
            return;
        }

        root_offset = get32(first + 4);       /* subDirList[0].subDirOffset */
    }

    patched_header_sectors = (int)((root_offset + SECTOR_DATA - 1) / SECTOR_DATA);
    patched_header = calloc((size_t)patched_header_sectors, SECTOR_DATA);

    if ((patched_header == NULL) || !read_bigfile(0, patched_header, root_offset))
    {
        free(patched_header);
        patched_header = NULL;
        return;
    }

    for (k = 0; k < new_unit_count; k++)
    {
        short id = (short)LOAD_HashUnit(new_unit_name[k]);
        short src = (short)LOAD_HashUnit(new_unit_source[k]);
        long src_offset = -1, src_files = 0, n, total;
        unsigned char *dir;
        ModFile *m;

        for (i = 0; i < num_dirs; i++)
        {
            const unsigned char *e = patched_header + 4 + i * 8;
            short eid = (short)(e[0] | (e[1] << 8));

            if (eid == id)
            {
                printf("[rewraithed] mods: unit %s already has a bigfile directory\n", new_unit_name[k]);
                src_offset = -2;
                break;
            }

            if (eid == src)
            {
                src_files = (short)(e[2] | (e[3] << 8));
                src_offset = get32(e + 4);
            }
        }

        if (src_offset == -2)
        {
            continue;
        }

        if (src_offset < 0)
        {
            fprintf(stderr, "[rewraithed] mods: units.txt: no bigfile directory for unit %s\n", new_unit_source[k]);
            continue;
        }

        if ((4 + (num_dirs + 1) * 8 > root_offset) || (mod_count >= MAX_MOD_FILES))
        {
            fprintf(stderr, "[rewraithed] mods: no room for another directory (%s)\n", new_unit_name[k]);
            break;
        }

        n = 0;
        for (i = 0; i < mod_count; i++)
        {
            n += !mod_files[i].is_dir && !mod_files[i].fallback;
        }

        total = 4 + (src_files + n) * 16;
        m = &mod_files[mod_count];
        memset(m, 0, sizeof(*m));
        m->sectors = (int)((total + SECTOR_DATA - 1) / SECTOR_DATA);
        dir = calloc((size_t)m->sectors, SECTOR_DATA);

        if ((dir == NULL) || !read_bigfile(src_offset, dir, 4 + src_files * 16))
        {
            free(dir);
            continue;
        }

        /* the source directory's files, then the mods files */
        put32(dir, src_files + n);
        for (i = 0, n = 0; i < mod_count; i++)
        {
            unsigned char *e;

            if (mod_files[i].is_dir || mod_files[i].fallback)
            {
                continue;
            }

            e = dir + 4 + (src_files + n) * 16;
            put32(e, mod_files[i].entry.fileHash);
            put32(e + 4, mod_files[i].entry.fileLen);
            put32(e + 8, mod_files[i].entry.filePos);
            put32(e + 12, mod_files[i].entry.checkSumFull);
            n++;
        }

        snprintf(m->path, sizeof(m->path), "(directory of %s)", new_unit_name[k]);
        m->data = dir;
        m->length = total;
        m->is_dir = 1;
        m->first_lba = mod_next_lba;
        mod_next_lba += m->sectors;
        mod_count++;

        {
            unsigned char *e = patched_header + 4 + num_dirs * 8;

            e[0] = (unsigned char)id;
            e[1] = (unsigned char)(id >> 8);
            e[2] = (unsigned char)(src_files + n);
            e[3] = (unsigned char)((src_files + n) >> 8);
            put32(e + 4, (m->first_lba - bigfile_base_lba) * SECTOR_DATA);
        }

        num_dirs++;
        put32(patched_header, num_dirs);

        printf("[rewraithed] mods: new unit %s (directory of %s, %ld files)\n",
            new_unit_name[k], new_unit_source[k], src_files + n);
    }
}

/* --- the Spirit Glyph's icon (-uncut, uncut_spirit.c) ---
 * The menu draws it from the eighth cell of the glyph icon sheet, an unused
 * swirl on the July disc. -uncut requires the April 14, 1999 prototype's
 * disc in the proto folder (port/shared/proto_disc.c, pc_main.c). That cell
 * and its palette are replaced by the Spirit Glyph's icon from April's
 * sheet (its fifth cell), and the sheet is served as a mods file. A
 * glphicon.crm in the mods folder comes first. The same as
 * tools/uncut_spirit_icon.py. */
#include "settings.h"
#include "proto_disc.h"

int port_has_flag(const char *name);  /* pc_main.c */

#define ICON_SHEET          "\\kain2\\object\\glphicon\\glphicon.crm"
#define ICON_SHEET_SIZE     8228
#define ICON_HEADER         36      /* file header and the image block's */
#define ICON_ROW            32      /* 64 4-bit texels, or a 16-colour palette */
#define ICON_CELL_ROWS      31
#define ICON_JULY_SWIRL     7
#define ICON_APRIL_SPIRIT   4

/* a file of the July disc's BIGFILE.DAT by hash, before the loader has read
 * its directories: every directory is searched */
static unsigned char *read_july_file(long hash, long *size)
{
    unsigned char word[4];
    unsigned char *dirs;
    long num_dirs, d;

    if (!read_bigfile(0, word, 4) || ((num_dirs = get32(word)) <= 0) || (num_dirs > 4096))
    {
        return NULL;
    }

    dirs = (unsigned char *)malloc(num_dirs * 8);

    if ((dirs == NULL) || !read_bigfile(4, dirs, num_dirs * 8))
    {
        free(dirs);
        return NULL;
    }

    for (d = 0; d < num_dirs; d++)
    {
        long offset = get32(dirs + d * 8 + 4);
        long num_files, i;
        unsigned char entry[16];

        if (!read_bigfile(offset, word, 4) || ((num_files = get32(word)) <= 0) || (num_files > 65536))
        {
            continue;
        }

        for (i = 0; i < num_files; i++)
        {
            if (read_bigfile(offset + 4 + i * 16, entry, 16) && (get32(entry) == hash))
            {
                unsigned char *data = (unsigned char *)malloc(get32(entry + 4));

                if ((data != NULL) && read_bigfile(get32(entry + 8), data, get32(entry + 4)))
                {
                    *size = get32(entry + 4);
                    free(dirs);
                    return data;
                }

                free(data);
                free(dirs);
                return NULL;
            }
        }
    }

    free(dirs);
    return NULL;
}

static int icon_sheet_ok(const unsigned char *sheet, long size)
{
    return (sheet != NULL) && (size == ICON_SHEET_SIZE) &&
           ((sheet[ICON_HEADER - 8] | (sheet[ICON_HEADER - 7] << 8)) == 16) &&
           ((sheet[ICON_HEADER - 4] | (sheet[ICON_HEADER - 3] << 8)) == 256);
}

static void add_proto_assets(void)
{
    char image[600];
    char problem[700];
    unsigned char *july;
    unsigned char *april;
    long julySize = 0;
    long aprilSize = 0;

    if (!port_has_flag("-uncut") || have_mod_file(ICON_SHEET))
    {
        return;
    }

    if (!proto_disc_locate(PROTO_DISC_APRIL, image, sizeof(image), problem, sizeof(problem)))
    {
        printf("[rewraithed] -uncut: no Spirit Glyph icon: %s\n", problem);
        return;
    }

    july = read_july_file(LOAD_HashName(ICON_SHEET), &julySize);
    april = proto_disc_read(image, ICON_SHEET, &aprilSize);

    if (icon_sheet_ok(july, julySize) && icon_sheet_ok(april, aprilSize))
    {
        memcpy(july + ICON_HEADER + ICON_JULY_SWIRL * ICON_CELL_ROWS * ICON_ROW,
            april + ICON_HEADER + ICON_APRIL_SPIRIT * ICON_CELL_ROWS * ICON_ROW, ICON_CELL_ROWS * ICON_ROW);
        memcpy(july + ICON_HEADER + (255 - ICON_JULY_SWIRL) * ICON_ROW,
            april + ICON_HEADER + (255 - ICON_APRIL_SPIRIT) * ICON_ROW, ICON_ROW);

        add_mod_data(ICON_SHEET, july, julySize, "the Spirit Glyph icon from the April prototype");
    }
    else
    {
        printf("[rewraithed] -uncut: no Spirit Glyph icon: the glyph icon sheets are not as expected\n");
    }

    free(july);
    free(april);
}

/* --- earlier areas (Load Earlier Areas in the launcher, EarlierAreas in
 * rewraithed.ini, or -earlierareas <date>) ---
 * The maps a prototype's disc had, extracted by the launcher to
 * proto\<date>\areas (port/shared/proto_areas.c), are served in place of the
 * disc's: every map that has the same name, and the ones the July build lacks.
 * They come before the mods folder's; edits of them go in proto\<date>\mods
 * (the level editor's), which comes first. A file is read when the game first asks
 * for it. A map the July build lacks has no bigfile directory: the game gets
 * the directory of another map of its area (LOAD_ChangeDirectoryByID, a fixup
 * in port/fixups.cmake), and any object or sound none of the two directories
 * has is looked up in every directory of the disc. An object the disc lacks
 * altogether comes from the prototype. */
#include "proto_areas.h"
#include "lost_levels.h"

const char *port_arg(const char *name);   /* port/src/pc_main.c */

#define MAX_EARLIER_UNITS 1024

static char earlier_date[PROTO_DATE_SIZE];
static char earlier_folder[MAX_PATH_LENGTH];
static short earlier_unit_ids[MAX_EARLIER_UNITS];
static char earlier_unit_names[MAX_EARLIER_UNITS][PROTO_UNIT_SIZE];
static int earlier_unit_count;

/* the disc's directory table, and the files of all of its directories */
static short *disc_dir_ids;
static long disc_dir_count;
static BigFileEntry *disc_entries;
static long disc_entry_count;

int port_earlier_areas_on(void)
{
    return earlier_date[0] != '\0';
}

static void earlier_unit(void *ctx, const char *unit, int startable)
{
    (void)ctx;
    (void)startable;

    if (earlier_unit_count < MAX_EARLIER_UNITS)
    {
        earlier_unit_ids[earlier_unit_count] = (short)LOAD_HashUnit((char *)unit);
        snprintf(earlier_unit_names[earlier_unit_count], PROTO_UNIT_SIZE, "%s", unit);
        earlier_unit_count++;
    }
}

static void earlier_file(void *ctx, const char *game_path, long length, unsigned long sum, int object)
{
    ModFile *m;

    (void)ctx;

    if ((mod_count >= MAX_MOD_FILES) || (length <= 0))
    {
        return;
    }

    m = &mod_files[mod_count];
    memset(m, 0, sizeof(*m));
    snprintf(m->path, sizeof(m->path), "%s", game_path);
    snprintf(m->disk, sizeof(m->disk), "%s%s", earlier_folder, game_path);
    m->size = length;
    m->fallback = object;
    m->length = (length + 3) & ~3;
    m->sectors = (m->length + SECTOR_DATA - 1) / SECTOR_DATA;
    m->first_lba = mod_next_lba;
    mod_next_lba += m->sectors;
    m->entry.fileHash = LOAD_HashName(m->path);
    m->entry.fileLen = m->length;
    m->entry.checkSumFull = (long)sum;
    mod_count++;
}

/* the directory table and every directory's files, for the lookups below
 * (read once) */
static void read_disc_directories(void)
{
    unsigned char word[4];
    unsigned char *dirs;
    long d;

    if (disc_entries != NULL)
    {
        return;
    }

    if (!read_bigfile(0, word, 4) || ((disc_dir_count = get32(word)) <= 0) || (disc_dir_count > 4096))
    {
        disc_dir_count = 0;
        return;
    }

    dirs = (unsigned char *)malloc(disc_dir_count * 8);
    disc_dir_ids = (short *)malloc(disc_dir_count * sizeof(short));

    if ((dirs == NULL) || (disc_dir_ids == NULL) || !read_bigfile(4, dirs, disc_dir_count * 8))
    {
        free(dirs);
        disc_dir_count = 0;
        return;
    }

    for (d = 0; d < disc_dir_count; d++)
    {
        long offset = get32(dirs + d * 8 + 4);
        long num_files, i;
        unsigned char *files;
        BigFileEntry *grown;

        disc_dir_ids[d] = (short)(dirs[d * 8] | (dirs[d * 8 + 1] << 8));

        if (!read_bigfile(offset, word, 4) || ((num_files = get32(word)) <= 0) || (num_files > 65536) ||
            ((files = (unsigned char *)malloc(num_files * 16)) == NULL))
        {
            continue;
        }

        grown = (BigFileEntry *)realloc(disc_entries, (disc_entry_count + num_files) * sizeof(BigFileEntry));

        if ((grown != NULL) && read_bigfile(offset + 4, files, num_files * 16))
        {
            disc_entries = grown;

            for (i = 0; i < num_files; i++)
            {
                BigFileEntry *e = &disc_entries[disc_entry_count++];

                e->fileHash = get32(files + i * 16);
                e->fileLen = get32(files + i * 16 + 4);
                e->filePos = get32(files + i * 16 + 8);
                e->checkSumFull = get32(files + i * 16 + 12);
            }
        }
        else if (grown != NULL)
        {
            disc_entries = grown;
        }

        free(files);
    }

    free(dirs);
}

/* lost\mods (the level editor's edits of the Lost Levels), lost\uncut
 * (-uncut's changes to the disc's units) and lost\sunlight (what -uncut's
 * Sunlight Forge is made from) are read on their own */
static int lost_own_folder(const char *game_path)
{
    return (_strnicmp(game_path, "\\mods\\", 6) == 0) || (_strnicmp(game_path, "\\uncut\\", 7) == 0) ||
        (_strnicmp(game_path, "\\sunlight\\", 10) == 0);
}

/* The lost folder's own files */
static void add_lost_file(const char *game_path, const char *disk_path, void *ctx)
{
    if (!lost_own_folder(game_path))
    {
        add_mod_file(game_path, disk_path, ctx);
    }
}

static void scan_lost_mods(const char *lost, port_mod_file_cb cb)
{
    char own_mods[MAX_PATH_LENGTH];

    snprintf(own_mods, sizeof(own_mods), "%s\\mods", lost);
    port_scan_folder(own_mods, cb, NULL);
}

static unsigned char *read_whole_file(const char *file, long *size)
{
    unsigned char *data;
    FILE *f;
    long n;

    if ((f = fopen(file, "rb")) == NULL)
    {
        return NULL;
    }

    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    data = (n > 0) ? (unsigned char *)malloc((size_t)n) : NULL;

    if ((data == NULL) || (fread(data, 1, (size_t)n, f) != (size_t)n))
    {
        free(data);
        data = NULL;
    }

    fclose(f);
    *size = n;
    return data;
}

/* -uncut: the music of the Lost Levels that name none (uncut_lost_music.c).
 * The first file added is the one served, so this comes right before the Lost
 * Levels' own files and reads the level editor's edits (lost\mods) first. */
static unsigned char *lost_music_read(void *ctx, const char *path, long *size)
{
    char folder[MAX_PATH_LENGTH];
    char file[MAX_PATH_LENGTH * 2];
    unsigned char *data;

    (void)ctx;

    lost_levels_folder(folder, sizeof(folder));
    snprintf(file, sizeof(file), "%s\\mods%s", folder, path);

    if ((data = read_whole_file(file, size)) == NULL)
    {
        snprintf(file, sizeof(file), "%s%s", folder, path);
        data = read_whole_file(file, size);
    }

    return data;
}

static void lost_music_add(void *ctx, const char *path, const unsigned char *data, long size)
{
    (void)ctx;
    add_mod_data(path, data, size, "-uncut's music");
}

static void add_uncut_lost_music(void)
{
    if (port_has_flag("-uncut"))
    {
        uncut_lost_music(lost_music_read, lost_music_add);
    }
}

/* -uncut: the way from the Smokestack to Kain's Retreat (uncut_lair_retreat.c).
 * Its rooms name their music, so this comes before add_uncut_lost_music. The
 * scenes come from the disc's cathedral. */
static unsigned char *lair_retreat_read(void *ctx, const char *path, long *size)
{
    unsigned char *data = lost_music_read(ctx, path, size);

    return (data != NULL) ? data : read_july_file(LOAD_HashName((char *)path), size);
}

static void lair_retreat_add(void *ctx, const char *path, const unsigned char *data, long size)
{
    (void)ctx;
    add_mod_data(path, data, size, "-uncut's way to the Retreat");
}

static void add_uncut_lair_retreat(void)
{
    char report[256];

    if (port_has_flag("-uncut"))
    {
        printf("[rewraithed] -uncut: %s: %s\n",
            uncut_lair_retreat(lair_retreat_read, lair_retreat_add, NULL, report, sizeof(report)) ?
                "from the Smokestack to Kain's Retreat" : "no way from the Smokestack to Kain's Retreat", report);
    }
}

static void add_earlier_areas(void)
{
    const char *date = port_arg("-earlierareas");
    int format;

    if (date == NULL)
    {
        date = port_settings.earlierAreas;
    }

    if ((date == NULL) || (date[0] == '\0'))
    {
        return;
    }

    /* the Lost Levels (Load Lost Levels in the launcher, port/shared/
     * lost_levels.h): the lost folder, as a mods folder that comes first
     * (its units.txt adds the units the disc lacks) */
    if (_stricmp(date, "lost") == 0)
    {
        if (!lost_levels_ready())
        {
            printf("[rewraithed] lost levels: not converted yet (Load Lost Levels in the launcher)\n");
            return;
        }

        lost_levels_folder(earlier_folder, sizeof(earlier_folder));
        add_uncut_lair_retreat();
        add_uncut_lost_music();
        scan_lost_mods(earlier_folder, add_mod_file);
        port_scan_folder(earlier_folder, add_lost_file, NULL);
        printf("[rewraithed] lost levels: from %s\n", earlier_folder);
        earlier_folder[0] = '\0';
        return;
    }

    snprintf(earlier_date, sizeof(earlier_date), "%s", date);
    proto_areas_folder(earlier_date, earlier_folder, sizeof(earlier_folder));
    format = proto_areas_read(earlier_date, NULL, NULL, NULL);

    if (format < 0)
    {
        printf("[rewraithed] earlier areas: no maps of the %s prototype in %s (Extract Earlier Areas in the launcher)\n",
            earlier_date, earlier_folder);
        earlier_date[0] = '\0';
        return;
    }

    if (format == 0)
    {
        printf("[rewraithed] earlier areas: the %s prototype's maps have an older level format the game can't load\n",
            earlier_date);
        earlier_date[0] = '\0';
        return;
    }

    /* the prototype's own mods (proto\<date>\mods, where the level editor
     * installs edits of its maps) come before its maps; the mods folder's come
     * after them */
    {
        char own_mods[MAX_PATH_LENGTH];
        size_t n;

        snprintf(own_mods, sizeof(own_mods), "%s", earlier_folder);
        n = strlen(own_mods);

        if ((n > 6) && (_stricmp(own_mods + n - 6, "\\areas") == 0))
        {
            snprintf(own_mods + n - 6, sizeof(own_mods) - (n - 6), "\\mods");
            port_scan_folder(own_mods, add_mod_file, NULL);
        }
    }

    proto_areas_read(earlier_date, earlier_unit, earlier_file, NULL);
    read_disc_directories();

    printf("[rewraithed] earlier areas: %d maps of the %s prototype\n", earlier_unit_count, earlier_date);
}

/* With -uncut, the Lost Levels' units the disc lacks (the Undercity's warp
 * gate leads to one, warpgate_hooks.c), when they are converted and none
 * were chosen to start in: their files, units.txt and objects, but not the
 * units the disc has (the Remaster's city4 is the Spirit Forge's). */
static void add_lost_new_unit_file(const char *game_path, const char *disk_path, void *ctx)
{
    const char *bin = strstr(game_path, "\\bin\\");

    if (lost_own_folder(game_path))
    {
        return;
    }

    if ((_strnicmp(game_path, "\\kain2\\area\\", 12) == 0) && (bin != NULL))
    {
        char unit[PROTO_UNIT_SIZE];
        short id;
        long d;

        snprintf(unit, sizeof(unit), "%.*s", (int)strcspn(bin + 5, "."), bin + 5);
        id = (short)LOAD_HashUnit(unit);

        for (d = 0; d < disc_dir_count; d++)
        {
            if (disc_dir_ids[d] == id)
            {
                return;
            }
        }
    }

    add_mod_file(game_path, disk_path, ctx);
}

/* -uncut: the files it changes, from the Lost Levels' conversion (the Water
 * Forge as aluka47, aluka14's textures and the forge's funnel,
 * lost_levels.c): before the Lost Levels themselves, whose funnel is the
 * forge's as aluka13 */
static void add_uncut_lost_files(void)
{
    char folder[MAX_PATH_LENGTH];
    char uncut[MAX_PATH_LENGTH];

    if (!port_has_flag("-uncut") || !lost_levels_ready())
    {
        return;
    }

    lost_levels_folder(folder, sizeof(folder));
    snprintf(uncut, sizeof(uncut), "%s\\uncut", folder);
    port_scan_folder(uncut, add_mod_file, NULL);
}

static void add_uncut_lost_units(void)
{
    char folder[MAX_PATH_LENGTH];

    if (!port_has_flag("-uncut") || !lost_levels_ready())
    {
        return;
    }

    lost_levels_folder(folder, sizeof(folder));

    /* chosen, they are all served already (add_earlier_areas) */
    if ((_stricmp(port_settings.earlierAreas, "lost") == 0) ||
        ((port_arg("-earlierareas") != NULL) && (_stricmp(port_arg("-earlierareas"), "lost") == 0)))
    {
        return;
    }

    read_disc_directories();
    add_uncut_lair_retreat();
    add_uncut_lost_music();
    scan_lost_mods(folder, add_lost_new_unit_file);
    port_scan_folder(folder, add_lost_new_unit_file, NULL);
    printf("[rewraithed] -uncut: the Lost Levels' own units, from %s\n", folder);
}

/* -uncut: the Fire Forge (the disc's aluka47, which the Water Forge
 * replaces) as huba12 behind huba11's doorway to huba18, made from the disc
 * (uncut_forges.c); it borrows aluka47's directory. Not with earlier
 * areas, which have their own huba11 (and the Lost Levels their own huba12). */
static unsigned char *fire_forge_read(void *ctx, const char *path, long *size)
{
    (void)ctx;
    return read_july_file(LOAD_HashName((char *)path), size);
}

static void fire_forge_add(void *ctx, const char *path, const unsigned char *data, long size)
{
    (void)ctx;
    add_mod_data(path, data, size, "-uncut's Fire Forge");
}

static void add_uncut_fire_forge(void)
{
    const char *earlier = port_arg("-earlierareas");
    char report[256];

    if (earlier == NULL)
    {
        earlier = port_settings.earlierAreas;
    }

    if (!port_has_flag("-uncut") || ((earlier != NULL) && (earlier[0] != '\0')))
    {
        return;
    }

    if (!uncut_fire_forge(fire_forge_read, fire_forge_add, NULL, report, sizeof(report)))
    {
        printf("[rewraithed] -uncut: no Fire Forge: %s\n", report);
        return;
    }

    if (new_unit_count < MAX_NEW_UNITS)
    {
        snprintf(new_unit_name[new_unit_count], 16, "%s", "huba12");
        snprintf(new_unit_source[new_unit_count], 16, "%s", "aluka47");
        new_unit_count++;
    }

    printf("[rewraithed] -uncut: the Fire Forge, %s\n", report);
}

/* -uncut: the Sunlight Forge as forge6 in bonus1's place, behind conecte1's
 * far doorway, made at start-up (uncut_forges.c) from the Lost Levels' forge6
 * as Load Lost Levels lays its textures out in conecte1's block
 * (lost\sunlight). Served before the Lost Levels' own forge6, so it is the
 * one loaded; it borrows the same directory (the Lost Levels' units.txt).
 * Not with earlier areas, as the Fire Forge. */
static unsigned char *sunlight_forge_read(void *ctx, const char *path, long *size)
{
    static const char lost[] = "\\kain2\\area\\forge\\bin\\";
    char file[MAX_PATH_LENGTH];

    (void)ctx;

    if (_strnicmp(path, lost, sizeof(lost) - 1) != 0)
    {
        return read_july_file(LOAD_HashName((char *)path), size);
    }

    lost_levels_folder(file, sizeof(file));
    snprintf(file + strlen(file), sizeof(file) - strlen(file), "\\sunlight\\%s", path + sizeof(lost) - 1);

    return read_whole_file(file, size);
}

static void sunlight_forge_add(void *ctx, const char *path, const unsigned char *data, long size)
{
    (void)ctx;
    add_mod_data(path, data, size, "-uncut's Sunlight Forge");
}

static void add_uncut_sunlight_forge(void)
{
    const char *earlier = port_arg("-earlierareas");
    char report[256];

    if (earlier == NULL)
    {
        earlier = port_settings.earlierAreas;
    }

    if (!port_has_flag("-uncut") || ((earlier != NULL) && (earlier[0] != '\0')) || !lost_levels_ready())
    {
        return;
    }

    if (!uncut_sunlight_forge(sunlight_forge_read, sunlight_forge_add, NULL, report, sizeof(report)))
    {
        printf("[rewraithed] -uncut: no Sunlight Forge: %s\n", report);
        return;
    }

    printf("[rewraithed] -uncut: the Sunlight Forge, %s\n", report);
}

/* -uncut: huba16's health upgrade on its ledge, with the scene every health
 * upgrade has (uncut_forges.c), made from the disc. Not with earlier areas,
 * which have their own huba16. */
static void huba16_add(void *ctx, const char *path, const unsigned char *data, long size)
{
    (void)ctx;
    add_mod_data(path, data, size, "-uncut's huba16");
}

static void add_uncut_huba16(void)
{
    const char *earlier = port_arg("-earlierareas");
    char report[256];

    if (earlier == NULL)
    {
        earlier = port_settings.earlierAreas;
    }

    if (!port_has_flag("-uncut") || ((earlier != NULL) && (earlier[0] != '\0')))
    {
        return;
    }

    if (!uncut_huba16(fire_forge_read, huba16_add, NULL, report, sizeof(report)))
    {
        printf("[rewraithed] -uncut: no health upgrade in huba16: %s\n", report);
        return;
    }

    printf("[rewraithed] -uncut: huba16's %s\n", report);
}

/* -uncut: the game continues after the second Kain fight (uncut_kain2.c).
 * The builder makes chrono1 with its sounds, chrono18 and under1 from the
 * disc's files, and they come before a mods folder's, as huba16. Earlier
 * areas have their own units, so the builder does not run with them. */
static void kain2_add(void *ctx, const char *path, const unsigned char *data, long size)
{
    (void)ctx;
    add_mod_data(path, data, size, "-uncut's second Kain fight");
}

static void add_uncut_kain2(void)
{
    const char *earlier = port_arg("-earlierareas");
    char report[256];

    if (earlier == NULL)
    {
        earlier = port_settings.earlierAreas;
    }

    if (!port_has_flag("-uncut") || ((earlier != NULL) && (earlier[0] != '\0')))
    {
        return;
    }

    if (!uncut_kain2(fire_forge_read, kain2_add, NULL, report, sizeof(report)))
    {
        printf("[rewraithed] -uncut: the second Kain fight ends the game: %s\n", report);
        return;
    }

    printf("[rewraithed] -uncut: after the second Kain fight, %s\n", report);
}

/* -uncut: Turel's fight in the Lost Levels' Smokestack. The builder's files
 * (uncut_turel_scene.c) come before the Lost Levels' own. It runs with the
 * Lost Levels as the earlier areas too: the units are the same files. */
static unsigned char *turel_read(void *ctx, const char *path, long *size)
{
    char file[MAX_PATH_LENGTH];
    unsigned char *data;

    (void)ctx;

    lost_levels_folder(file, sizeof(file));
    snprintf(file + strlen(file), sizeof(file) - strlen(file), "%s", path);

    data = read_whole_file(file, size);

    /* the sound banks and the units that give sounds are the disc's */
    return (data != NULL) ? data : read_july_file(LOAD_HashName((char *)path), size);
}

static void turel_add(void *ctx, const char *path, const unsigned char *data, long size)
{
    (void)ctx;
    add_mod_data(path, data, size, "-uncut's Turel fight");
}

static void add_uncut_turel(void)
{
    char report[256];

    if (!port_has_flag("-uncut") || !lost_levels_ready())
    {
        return;
    }

    if (!uncut_turel_scene(turel_read, turel_add, NULL, report, sizeof(report)))
    {
        printf("[rewraithed] -uncut: no Turel fight: %s\n", report);
        return;
    }

    printf("[rewraithed] -uncut: Turel's fight, %s\n", report);
}

/* -uncut: two objects of the disc get one more keylist from the April disc. They
 * are the Spirit Glyph's cast (uncut_spirit_cast.c) and the arms of a possessed
 * Turelim at a lever (uncut_monster_clip.c). An object in the mods folder comes
 * first. Without the cast, the Spirit Glyph is off (uncut_spirit.c). Without the
 * arms, he works a lever as he stands. */
static unsigned char *april_read(void *ctx, const char *path, long *size)
{
    return proto_disc_read((const char *)ctx, path, size);
}

static void april_clip_add(void *ctx, const char *path, const unsigned char *data, long size)
{
    (void)ctx;
    add_mod_data(path, data, size, "-uncut's animation");
}

static void add_uncut_april_clips(void)
{
    static const struct
    {
        const char *path;
        int (*build)(UncutReadFile readMain, UncutReadFile readApril, UncutAddFile add, void *ctx, char *report, size_t reportSize);
        const char *made, *off;
    } clip[] =
    {
        { UNCUT_RAZIEL_DRM, uncut_spirit_cast_anim, "the Spirit Glyph's cast, ", "the Spirit Glyph is off: " },
        { UNCUT_MORLOCK_DRM, uncut_monster_clip, "", "" }
    };
    char image[600];
    char report[700];
    int i, made;

    for (i = 0; port_has_flag("-uncut") && (i < (int)(sizeof(clip) / sizeof(clip[0]))); i++)
    {
        if (!have_mod_file(clip[i].path))
        {
            made = proto_disc_locate(PROTO_DISC_APRIL, image, sizeof(image), report, sizeof(report)) &&
                clip[i].build(fire_forge_read, april_read, april_clip_add, image, report, sizeof(report));
            printf("[rewraithed] -uncut: %s%s\n", made ? clip[i].made : clip[i].off, report);
        }
    }
}

/* For LOAD_ChangeDirectoryByID: the index in the directory table that stands
 * in for an earlier map's missing directory, or -1. Another map of its area
 * (the same name up to the number) if the disc has one, else the first map's. */
int port_earlier_directory(int id, const BigFileDirEntry *list, int count)
{
    int i, k;

    if (!port_earlier_areas_on() || (id == 0))
    {
        return -1;
    }

    for (i = 0; i < count; i++)
    {
        if (list[i].streamUnitID == id)
        {
            return -1;
        }
    }

    for (k = 0; k < earlier_unit_count; k++)
    {
        if (earlier_unit_ids[k] == (short)id)
        {
            break;
        }
    }

    if (k == earlier_unit_count)
    {
        return -1;
    }

    {
        char name[PROTO_UNIT_SIZE];
        size_t n = strcspn(earlier_unit_names[k], "0123456789");
        int number;

        for (number = 0; number < 100; number++)
        {
            snprintf(name, sizeof(name), "%.*s%d", (int)n, earlier_unit_names[k], number);

            for (i = 0; i < count; i++)
            {
                if (list[i].streamUnitID == (short)LOAD_HashUnit(name))
                {
                    return i;
                }
            }
        }
    }

    return (count > 1) ? 1 : -1;
}

/* a file no directory the game has read lists: any directory's, else the
 * prototype's own object */
static BigFileEntry *earlier_disc_entry(long hash)
{
    long i;

    for (i = 0; i < disc_entry_count; i++)
    {
        if (disc_entries[i].fileHash == hash)
        {
            return &disc_entries[i];
        }
    }

    for (i = 0; i < mod_count; i++)
    {
        if (mod_files[i].fallback && (mod_files[i].entry.fileHash == hash))
        {
            if (!mod_files[i].reported)
            {
                mod_files[i].reported = 1;
                printf("[rewraithed] earlier areas: loading %s from the %s prototype (the disc has none)\n",
                    mod_files[i].path, earlier_date);
            }

            return &mod_files[i].entry;
        }
    }

    return NULL;
}

/* a file's data, read the first time the drive asks for one of its sectors */
static int load_mod_file(ModFile *m)
{
    FILE *f;

    if (m->data != NULL)
    {
        return 1;
    }

    m->data = calloc((size_t)m->sectors, SECTOR_DATA);
    f = fopen(m->disk, "rb");

    if ((m->data == NULL) || (f == NULL) || (fread(m->data, 1, (size_t)m->size, f) != (size_t)m->size))
    {
        fprintf(stderr, "[rewraithed] earlier areas: cannot read %s\n", m->disk);

        if (f != NULL)
        {
            fclose(f);
        }

        return m->data != NULL;
    }

    fclose(f);

    return 1;
}

/* -uncut: the snow canyon leads to the Smokestack, and Dumah's area to the
 * Oracle's Cave (uncut_routes.c). The files are those of the disc, the Lost
 * Levels and the two prototypes. Not with earlier areas, as the Fire Forge. */
static unsigned char *routes_read(void *ctx, const char *build, const char *path, long *size)
{
    char (*image)[600] = ctx;
    unsigned char *data;

    if (build != NULL)
    {
        return proto_disc_read(image[(strcmp(build, APRIL) == 0) ? PROTO_DISC_APRIL : PROTO_DISC_FEBRUARY], path, size);
    }

    data = read_july_file(LOAD_HashName((char *)path), size);

    return (data != NULL) ? data : lost_music_read(NULL, path, size);
}

static void routes_add(void *ctx, const char *path, const unsigned char *data, long size)
{
    (void)ctx;
    add_mod_data(path, data, size, "-uncut's ways to the Smokestack and the Oracle's Cave");
}

static void add_uncut_routes(void)
{
    static const char *const unit[] = { "adda1", "adda2" };
    const char *earlier = port_arg("-earlierareas");
    char report[700];
    char image[PROTO_DISC_COUNT][600];
    int i, found = 1;

    if (earlier == NULL)
    {
        earlier = port_settings.earlierAreas;
    }

    if (!port_has_flag("-uncut") || ((earlier != NULL) && (earlier[0] != '\0')))
    {
        return;
    }

    for (i = 0; found && (i < PROTO_DISC_COUNT); i++)
    {
        found = proto_disc_locate(i, image[i], sizeof(image[i]), report, sizeof(report));
    }

    if (!found || !uncut_routes(routes_read, routes_add, image, report, sizeof(report)))
    {
        printf("[rewraithed] -uncut: no way to the Smokestack: %s\n", report);
        return;
    }

    for (i = 0; (i < 2) && (new_unit_count < MAX_NEW_UNITS); i++)     /* they borrow the directory of the room that adda1 takes the place of */
    {
        snprintf(new_unit_name[new_unit_count], 16, "%s", unit[i]);
        snprintf(new_unit_source[new_unit_count], 16, "%s", "nightb11");
        new_unit_count++;
    }

    printf("[rewraithed] -uncut: %s\n", report);
}

/* --- mod folders (the launcher's Mods window, port/shared/mod_folders.h) ---
 * The mods folder's folders with a mod.ini that [Mods] turns on, in the
 * window's order (folder names alphabetically), each before the next and
 * before the mods folder's loose files: the first file for a path wins. */
static void add_mod_folders(void)
{
    static FolderMod folders[MAX_FOLDER_MODS];
    int count = mod_folders_list(folders, MAX_FOLDER_MODS);
    int i, k;

    for (i = 0; i < count; i++)
    {
        for (k = 0; k < port_settings.folderModCount; k++)
        {
            if (_stricmp(port_settings.folderMods[k], folders[i].folder) == 0)
            {
                printf("[rewraithed] mods: %s (mods\\%s)\n", folders[i].name, folders[i].folder);
                port_scan_mod_folder(folders[i].folder, add_mod_file, NULL);
                break;
            }
        }
    }
}

/* For the CD drive: puts the patched directory table into the bigfile's first sectors. */
void port_mod_patch_sector(int lba, unsigned char *data)
{
    if ((patched_header != NULL) && (lba >= bigfile_base_lba) && (lba < bigfile_base_lba + patched_header_sectors))
    {
        long part = lba - bigfile_base_lba;
        long bytes = SECTOR_DATA;

        memcpy(data, patched_header + part * SECTOR_DATA, bytes);
    }
}

/* Finds BIGFILE.DAT the same way the loader does, then the mods. */
void LOAD_InitCdLoader(char *bigFileName, char *voiceFileName)
{
    CdlFILE fp;
    int i;

    if (CdSearchFile(&fp, bigFileName) != NULL)
    {
        bigfile_base_lba = CdPosToInt(&fp.pos);

        /* virtual sectors start after the last sector of the disc */
        mod_next_lba = port_cd_image_sectors() + 1000;

        /* every directory's files: a file the game asks for in a directory
         * that doesn't list it is found in another (the Underworld's
         * rechargers, qol.c, use pillars1's objects while under1's
         * directory is the current one) */
        read_disc_directories();
        add_uncut_fire_forge();
        add_uncut_sunlight_forge();
        add_uncut_huba16();
        add_uncut_kain2();
        add_uncut_routes();
        add_uncut_turel();
        add_uncut_lost_files();
        add_earlier_areas();
        add_uncut_lost_units();
        add_mod_folders();
        port_scan_mods_folder(add_mod_file, NULL);
        add_proto_assets();
        add_uncut_april_clips();

        for (i = 0; i < mod_count; i++)
        {
            mod_files[i].entry.filePos = (mod_files[i].first_lba - bigfile_base_lba) * SECTOR_DATA;
        }

        build_unit_directories();

        if (mod_next_lba >= (100 * 60 * 75) - 150)
        {
            fprintf(stderr, "[rewraithed] mods: too much data for the CD address range\n");
            mod_count = 0;
            free(patched_header);
            patched_header = NULL;
        }
    }

    LOAD_InitCdLoader_psx(bigFileName, voiceFileName);
}

BigFileEntry *LOAD_GetBigFileEntryByHash(long hash)
{
    int i;

    for (i = 0; i < mod_count; i++)
    {
        if (!mod_files[i].is_dir && !mod_files[i].fallback && (mod_files[i].entry.fileHash == hash))
        {
            if (!mod_files[i].reported)
            {
                mod_files[i].reported = 1;
                if (mod_files[i].disk[0] != '\0')
                {
                    printf("[rewraithed] earlier areas: loading %s from the %s prototype\n", mod_files[i].path, earlier_date);
                }
                else
                {
                    printf("[rewraithed] mods: loading %s from the mods folder\n", mod_files[i].path);
                }
            }

            return &mod_files[i].entry;
        }
    }

    {
        BigFileEntry *entry = LOAD_GetBigFileEntryByHash_psx(hash);

        /* not in the current directory or the root: any directory's, then
         * an earlier area's own object */
        if (entry == NULL)
        {
            entry = earlier_disc_entry(hash);
        }

        return entry;
    }
}

/* For the CD drive: the 2048 data bytes of a virtual sector, or NULL. */
const unsigned char *port_mod_sector(int lba)
{
    int i;

    for (i = 0; i < mod_count; i++)
    {
        ModFile *m = &mod_files[i];

        if ((lba >= m->first_lba) && (lba < m->first_lba + m->sectors))
        {
            if ((m->data == NULL) && ((m->disk[0] == '\0') || !load_mod_file(m)))
            {
                return NULL;
            }

            return m->data + (size_t)(lba - m->first_lba) * SECTOR_DATA;
        }
    }

    return NULL;
}

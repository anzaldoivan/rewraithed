/*
 * Textures of the port's own, which are not in video memory (PsyX_PortSetExtTexture,
 * port/psycross/psyx_port.cpp). A polygon's texture page has bit 15 for them, and the
 * number of the texture in the low 5 bits.
 *
 * With PORT_PAGE_SHEET the texture is the sheet of a mod's terrain (mod.ini's textures=),
 * and the low bits are the number of a tile of it. All tiles are one texture, so that a
 * room is drawn in few batches. With PORT_PAGE_MAP too it is the world map's sheet.
 */
#ifndef REWRAITHED_TEXTURES_H
#define REWRAITHED_TEXTURES_H

#define PORT_PAGE_OUTSIDE       0x8000
#define PORT_PAGE_SHEET         0x1000
#define PORT_PAGE_MAP           0x2000
#define PORT_PAGE_NUMBER        0x1F

/* the CLUT of a polygon that is all of its own colour, but for the holes of its texture:
 * the fog under a distant one (hasm_terrain.c) */
#define PORT_CLUT_FLAT          0x3FFF

#define PORT_SHEET_SLOT         32      /* after those a page has room for */
#define PORT_MAP_SLOT           33
#define PORT_SHEET_TILE         256     /* what a polygon's coordinates reach */
#define PORT_SHEET_COLUMNS      4
#define PORT_SHEET_WIDTH        (PORT_SHEET_TILE * PORT_SHEET_COLUMNS)
#define PORT_SHEET_MOST_ROWS    8

static inline int port_page_slot(int page)
{
    if (page & PORT_PAGE_SHEET)
    {
        return (page & PORT_PAGE_MAP) ? PORT_MAP_SLOT : PORT_SHEET_SLOT;
    }

    return page & PORT_PAGE_NUMBER;
}

/* The page that the vertex shader makes the tile's place in the sheet from: it takes
 * bits 0 to 3 for steps of 64, and the ones above them for steps of 256. */
static inline int port_page_place(int page)
{
    int tile = page & PORT_PAGE_NUMBER;

    if (!(page & PORT_PAGE_OUTSIDE))
    {
        return page & ~0x4000;      /* a mark of the port's, for the texture filter */
    }

    return (page & PORT_PAGE_SHEET) ? ((tile % PORT_SHEET_COLUMNS) * 4) | ((tile / PORT_SHEET_COLUMNS) * 16) : 0;
}

#endif

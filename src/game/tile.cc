#include "game/tile.h"

#include <assert.h>
#include <limits.h>
#include <math.h>
#include <string.h>

#include <algorithm>

#include "game/config.h"
#include "game/gconfig.h"
#include "game/gmouse.h"
#include "game/light.h"
#include "game/map.h"
#include "game/object.h"
#include "platform_compat.h"
#include "plib/color/color.h"
#include "plib/gnw/debug.h"
#include "plib/gnw/grbuf.h"
#include "plib/gnw/input.h"

namespace fallout {

#define TILE_IS_VALID(tile) ((tile) >= 0 && (tile) < grid_size)

struct RightsideUpTableEntry {
    int offset;
    int length;
};

struct UpsideDownTableEntry {
    int offset;
    int length;
};

struct TileVertex {
    int offset;
    int tileOffsets[2];
    int intensity;
};

struct RightsideUpTriangle {
    int vertex0;
    int vertex1;
    int vertex2;
};

struct UpsideDownTriangle {
    int vertex0;
    int vertex1;
    int vertex2;
};

static void refresh_mapper(Rect* rect, int elevation);
static void refresh_game(Rect* rect, int elevation);
static bool tile_on_edge(int tile);
static void roof_fill_on(int x, int y, int elevation);
static void roof_fill_off(int x, int y, int elevation);
static void roof_draw(int fid, int x, int y, Rect* rect, int light);

static int floor_draw_calls = 0;
static int floor_draw_skipped = 0;
static int floor_draw_art_null = 0;
static int floor_draw_ok = 0;
static int floor_draw_tile_fail = 0;

// 0x508330
static bool borderInitialized = false;

// 0x508334
static bool scroll_blocking_on = true;

// 0x508338
static bool scroll_limiting_on = true;

// 0x50833C
static bool show_roof = true;

// 0x508340
static bool show_grid = false;

// 0x508344
static TileWindowRefreshElevationProc* tile_refresh = refresh_game;

// 0x508348
static bool refresh_enabled = true;

// 0x50834C
int off_tile[2][6] = {
    {
        16,
        32,
        16,
        -16,
        -32,
        -16,
    },
    {
        -12,
        0,
        12,
        12,
        0,
        -12,
    }
};

// 0x50837C
static RightsideUpTableEntry rightside_up_table[13] = {
    { -1, 2 },
    { 78, 2 },
    { 76, 6 },
    { 73, 8 },
    { 71, 10 },
    { 68, 14 },
    { 65, 16 },
    { 63, 18 },
    { 61, 20 },
    { 58, 24 },
    { 55, 26 },
    { 53, 28 },
    { 50, 32 },
};

// 0x5083E4
static UpsideDownTableEntry upside_down_table[13] = {
    { 0, 32 },
    { 48, 32 },
    { 49, 30 },
    { 52, 26 },
    { 55, 24 },
    { 57, 22 },
    { 60, 18 },
    { 63, 16 },
    { 65, 14 },
    { 67, 12 },
    { 70, 8 },
    { 73, 6 },
    { 75, 4 },
};

// 0x50844C
static TileVertex verticies[10] = {
    { 16, -1, -201, 0 },
    { 48, -2, -2, 0 },
    { 960, 0, 0, 0 },
    { 992, 199, -1, 0 },
    { 1024, 198, 198, 0 },
    { 1936, 200, 200, 0 },
    { 1968, 399, 199, 0 },
    { 2000, 398, 398, 0 },
    { 2912, 400, 400, 0 },
    { 2944, 599, 399, 0 },
};

// 0x5084EC
static RightsideUpTriangle rightside_up_triangles[5] = {
    { 2, 3, 0 },
    { 3, 4, 1 },
    { 5, 6, 3 },
    { 6, 7, 4 },
    { 8, 9, 6 },
};

// 0x508528
static UpsideDownTriangle upside_down_triangles[5] = {
    { 0, 3, 1 },
    { 2, 5, 3 },
    { 3, 6, 4 },
    { 5, 8, 6 },
    { 6, 9, 7 },
};

// 0x665274
static int intensity_map[3280];

// Deltas to perform tile calculations in given direction.
//
// 0x6685B4
static int dir_tile[2][6];

// 0x6685E4
static Rect tile_border;

// 0x6685F4
static Rect buf_rect;

// 0x668604
static unsigned char tile_grid_blocked[512];

// 0x668804
static unsigned char tile_grid_occupied[512];

// 0x668A04
static unsigned char tile_mask[512];

// 0x668C04
static unsigned char tile_grid[32 * 16];

// 0x668E04
static int tile_offy;

// 0x668E08
static int tile_offx;

// 0x668E0C
static int square_y;

// 0x668E10
static int square_x;

// 0x668E14
static int square_offx;

// 0x668E18
static int square_offy;

// 0x668E1C
static int buf_length;

// 0x668E20
static TileWindowRefreshProc* blit;

// 0x668E24
static int tile_x;

// 0x668E28
static int tile_y;

// 0x668E2C
static int buf_full;

// 0x668E30
static int buf_width;

// 0x668E34
static int square_size;

// Number of tiles horizontally.
//
// Currently this value is always 200.
//
// 0x668E38
static int grid_width;

// 0x668E3C
static TileData** squares;

// 0x668E40
static unsigned char* buf;

// Number of tiles vertically.
//
// Currently this value is always 200.
//
// 0x668E44
static int grid_length;

// The number of tiles in the hex grid.
//
// 0x668E48
static int grid_size;

// 0x668E4C
static int square_length;

// 0x668E50
static int square_width;

// 0x668E54
int tile_center_tile;

// 0x49D880
int tile_init(TileData** squareGrid, int squareGridWidth, int squareGridHeight, int hexGridWidth, int hexGridHeight, unsigned char* buffer, int windowWidth, int windowHeight, int windowPitch, TileWindowRefreshProc* windowRefreshProc)
{
    int maskValue;
    int maskIndex;
    int maskThreshold;

    int row;
    int rowOffset;
    int rowRight;
    int rowRightIndex;
    int rowLeftIndex;
    int rowLeft;

    square_width = squareGridWidth;
    squares = squareGrid;
    grid_length = hexGridHeight;
    square_length = squareGridHeight;
    grid_width = hexGridWidth;
    dir_tile[0][0] = -1;
    dir_tile[0][4] = 1;
    dir_tile[1][1] = -1;
    grid_size = hexGridWidth * hexGridHeight;
    dir_tile[1][3] = 1;
    buf = buffer;
    buf_width = windowWidth;
    buf_length = windowHeight;
    buf_full = windowPitch;
    buf_rect.lrx = windowWidth - 1;
    square_size = squareGridHeight * squareGridWidth;
    buf_rect.lry = windowHeight - 1;
    buf_rect.ulx = 0;
    blit = windowRefreshProc;
    buf_rect.uly = 0;
    dir_tile[0][1] = hexGridWidth - 1;
    dir_tile[0][2] = hexGridWidth;
    show_grid = 0;
    dir_tile[0][3] = hexGridWidth + 1;
    dir_tile[1][2] = hexGridWidth;
    dir_tile[0][5] = -hexGridWidth;
    dir_tile[1][0] = -hexGridWidth - 1;
    dir_tile[1][4] = 1 - hexGridWidth;
    dir_tile[1][5] = -hexGridWidth;

    maskValue = 0;
    maskIndex = 0;
    do {
        maskThreshold = 64;
        do {
            tile_mask[maskIndex++] = maskThreshold > maskValue;
            maskThreshold -= 4;
        } while (maskThreshold);

        do {
            tile_mask[maskIndex++] = maskThreshold > maskValue ? 2 : 0;
            maskThreshold += 4;
        } while (maskThreshold != 64);

        maskValue += 16;
    } while (maskValue != 64);

    maskValue = 0;
    do {
        maskThreshold = 0;
        do {
            tile_mask[maskIndex++] = 0;
            maskThreshold++;
        } while (maskThreshold < 32);
        maskValue++;
    } while (maskValue < 8);

    maskValue = 0;
    do {
        maskThreshold = 0;
        do {
            tile_mask[maskIndex++] = maskThreshold > maskValue ? 0 : 3;
            maskThreshold += 4;
        } while (maskThreshold != 64);

        maskThreshold = 64;
        do {
            tile_mask[maskIndex++] = maskThreshold > maskValue ? 0 : 4;
            maskThreshold -= 4;
        } while (maskThreshold);

        maskValue += 16;
    } while (maskValue != 64);

    buf_fill(tile_grid, 32, 16, 32, 0);
    draw_line(tile_grid, 32, 16, 0, 31, 4, colorTable[4228]);
    draw_line(tile_grid, 32, 31, 4, 31, 12, colorTable[4228]);
    draw_line(tile_grid, 32, 31, 12, 16, 15, colorTable[4228]);
    draw_line(tile_grid, 32, 0, 12, 16, 15, colorTable[4228]);
    draw_line(tile_grid, 32, 0, 4, 0, 12, colorTable[4228]);
    draw_line(tile_grid, 32, 16, 0, 0, 4, colorTable[4228]);

    buf_fill(tile_grid_occupied, 32, 16, 32, 0);
    draw_line(tile_grid_occupied, 32, 16, 0, 31, 4, colorTable[31]);
    draw_line(tile_grid_occupied, 32, 31, 4, 31, 12, colorTable[31]);
    draw_line(tile_grid_occupied, 32, 31, 12, 16, 15, colorTable[31]);
    draw_line(tile_grid_occupied, 32, 0, 12, 16, 15, colorTable[31]);
    draw_line(tile_grid_occupied, 32, 0, 4, 0, 12, colorTable[31]);
    draw_line(tile_grid_occupied, 32, 16, 0, 0, 4, colorTable[31]);

    buf_fill(tile_grid_blocked, 32, 16, 32, 0);
    draw_line(tile_grid_blocked, 32, 16, 0, 31, 4, colorTable[31744]);
    draw_line(tile_grid_blocked, 32, 31, 4, 31, 12, colorTable[31744]);
    draw_line(tile_grid_blocked, 32, 31, 12, 16, 15, colorTable[31744]);
    draw_line(tile_grid_blocked, 32, 0, 12, 16, 15, colorTable[31744]);
    draw_line(tile_grid_blocked, 32, 0, 4, 0, 12, colorTable[31744]);
    draw_line(tile_grid_blocked, 32, 16, 0, 0, 4, colorTable[31744]);

    for (row = 0; row < 16; row++) {
        rowOffset = row * 32;
        rowRight = 31;
        rowRightIndex = rowOffset + 31;

        if (tile_grid_blocked[rowRightIndex] == 0) {
            do {
                --rowRight;
                --rowRightIndex;
            } while (rowRight > 0 && tile_grid_blocked[rowRightIndex] == 0);
        }

        rowLeftIndex = 0;
        rowLeft = rowOffset;
        if (tile_grid_blocked[rowOffset] == 0) {
            do {
                ++rowLeftIndex;
                ++rowLeft;
            } while (rowLeftIndex < 32 && tile_grid_blocked[rowLeft] == 0);
        }

        draw_line(tile_grid_blocked, 32, rowLeftIndex, row, rowRight, row, colorTable[31744]);
    }

    // In order to calculate scroll borders correctly we need to pretend
    // we're at original resolution. Since border is calculated only once
    // at start, there is not need to change it all the time.
    buf_width = ORIGINAL_ISO_WINDOW_WIDTH;
    buf_length = ORIGINAL_ISO_WINDOW_HEIGHT;

    tile_set_center(hexGridWidth * (hexGridHeight / 2) + hexGridWidth / 2, TILE_SET_CENTER_FLAG_IGNORE_SCROLL_RESTRICTIONS);
    tile_set_border(windowWidth, windowHeight, hexGridWidth, hexGridHeight);

    // Restore actual window size and set center one more time
    // to calculate correct screen offsets, which are required
    // for subsequent object update area calculations.
    buf_width = windowWidth;
    buf_length = windowHeight;

    tile_set_center(hexGridWidth * (hexGridHeight / 2) + hexGridWidth / 2, TILE_SET_CENTER_FLAG_IGNORE_SCROLL_RESTRICTIONS);

    char* executable;
    config_get_string(&game_config, GAME_CONFIG_SYSTEM_KEY, GAME_CONFIG_EXECUTABLE_KEY, &executable);
    if (compat_stricmp(executable, "mapper") == 0) {
        tile_refresh = refresh_mapper;
    }

    return 0;
}

// 0x49DDC8
void tile_set_border(int windowWidth, int windowHeight, int hexGridWidth, int hexGridHeight)
{
    // TODO: Borders, scroll blockers and tile system overall
    // were designed with 640x480 in mind, so using windowWidth
    // and windowHeight is meaningless for calculating borders.
    // For now keep borders for original resolution.
    int topLeftCornerTile = tile_num(-320, -240, 0);
    int bottomLeftCornerTile = tile_num(-320, ORIGINAL_ISO_WINDOW_HEIGHT + 240, 0);

    tile_border.ulx = abs(hexGridWidth - 1 - bottomLeftCornerTile % hexGridWidth - tile_x) + 6;
    tile_border.uly = abs(tile_y - topLeftCornerTile / hexGridWidth) + 7;
    tile_border.lrx = hexGridWidth - tile_border.ulx - 1;
    tile_border.lry = hexGridHeight - tile_border.uly - 1;

    if ((tile_border.ulx & 1) == 0) {
        tile_border.ulx++;
    }

    if ((tile_border.lrx & 1) == 0) {
        tile_border.ulx--;
    }

    borderInitialized = true;
}

// Logs non-zero pixel counts in the top area of the display buffer.
static void tile_log_stage_top_pixels(const char* stage)
{
    int window_h = buf_length;
    int ui_h = 120;
    int top_h = window_h - ui_h;
    if (top_h < 0) {
        top_h = 0;
    }

    long total = (long)buf_width * top_h;
    long non_zero = 0;

    for (int row = 0; row < top_h; row++) {
        unsigned char* p = buf + buf_full * row;
        for (int col = 0; col < buf_width; col++) {
            if (p[col] != 0) {
                non_zero++;
            }
        }
    }

    int non_zero_pct = total ? (int)((non_zero * 100 + total / 2) / total) : 0;
}

// Public wrapper for map-level sampling of top display pixels during map scrolling.
void tile_log_stage_top_pixels_public(const char* stage)
{
    tile_log_stage_top_pixels(stage);
}

// 0x49DE80
void tile_reset()
{
}

// 0x49DE80
void tile_exit()
{
}

// 0x49DE8C
void tile_disable_refresh()
{
    refresh_enabled = false;
}

// 0x49DE98
void tile_enable_refresh()
{
    refresh_enabled = true;
}

// 0x49DEA4
void tile_refresh_rect(Rect* rect, int elevation)
{
    if (refresh_enabled) {
        if (elevation == map_elevation) {
            tile_refresh(rect, elevation);
        }
    }
}

// 0x49DEBC
void tile_refresh_display()
{
    if (refresh_enabled) {
        tile_refresh(&buf_rect, map_elevation);
    }
}

// 0x49DEDC
int tile_set_center(int tile, int flags)
{
    if (!TILE_IS_VALID(tile)) {
        return -1;
    }

    if ((flags & TILE_SET_CENTER_FLAG_IGNORE_SCROLL_RESTRICTIONS) == 0) {
        if (scroll_limiting_on) {
            int tileScreenX, tileScreenY;
            tile_coord(tile, &tileScreenX, &tileScreenY, map_elevation);

            int dudeScreenX, dudeScreenY;
            tile_coord(obj_dude->tile, &dudeScreenX, &dudeScreenY, map_elevation);

            int dx = abs(dudeScreenX - tileScreenX);
            int dy = abs(dudeScreenY - tileScreenY);

            if (dx > abs(dudeScreenX - tile_offx)
                || dy > abs(dudeScreenY - tile_offy)) {
                if (dx >= 480 || dy >= 400) {
                    return -1;
                }
            }
        }

        if (scroll_blocking_on) {
            if (obj_scroll_blocking_at(tile, map_elevation) == 0) {
                return -1;
            }
        }
    }

    int new_tile_x = grid_width - 1 - tile % grid_width;
    int new_tile_y = tile / grid_width;

    if (borderInitialized) {
        if (new_tile_x <= tile_border.ulx || new_tile_x >= tile_border.lrx || new_tile_y <= tile_border.uly || new_tile_y >= tile_border.lry) {
            return -1;
        }
    }

    tile_y = new_tile_y;
    tile_offx = (buf_width - 32) / 2;
    tile_x = new_tile_x;
    tile_offy = (buf_length - 16) / 2;

    if (tile_x & 1) {
        tile_x -= 1;
        tile_offx -= 32;
    }

    square_x = tile_x / 2;
    square_y = tile_y / 2;
    square_offx = tile_offx - 16;
    square_offy = tile_offy - 2;

    if (tile_y & 1) {
        square_offy -= 12;
        square_offx -= 16;
    }

    tile_center_tile = tile;

    // CE: Updates bounds screen coordinates.
    tile_update_bounds_rect();

    if ((flags & TILE_SET_CENTER_REFRESH_WINDOW) != 0) {
        // NOTE: Uninline.
        tile_refresh_display();
    }

    return 0;
}

// 0x49E138
static void refresh_mapper(Rect* rect, int elevation)
{
    Rect rectToUpdate;

    if (rect_inside_bound(rect, &buf_rect, &rectToUpdate) == -1) {
        return;
    }

    buf_fill(buf + buf_full * rectToUpdate.uly + rectToUpdate.ulx,
        rectToUpdate.lrx - rectToUpdate.ulx + 1,
        rectToUpdate.lry - rectToUpdate.uly + 1,
        buf_full,
        0);

    // Diagnostic sampling for autorun.
    tile_log_stage_top_pixels("BEFORE_DRAW");

    square_render_floor(&rectToUpdate, elevation);
    tile_log_stage_top_pixels("AFTER_FLOOR");

    grid_render(&rectToUpdate, elevation);

    obj_render_pre_roof(&rectToUpdate, elevation);
    tile_log_stage_top_pixels("AFTER_PRE_ROOF");

    square_render_roof(&rectToUpdate, elevation);
    tile_log_stage_top_pixels("AFTER_ROOF");

    obj_render_post_roof(&rectToUpdate, elevation);
    tile_log_stage_top_pixels("AFTER_POST_ROOF");

    blit(&rectToUpdate);
}

// 0x49E1CC
static void refresh_game(Rect* rect, int elevation)
{
    Rect rectToUpdate;

    if (rect_inside_bound(rect, &buf_rect, &rectToUpdate) == -1) {
        return;
    }

    buf_fill(buf + buf_full * rectToUpdate.uly + rectToUpdate.ulx,
        rectGetWidth(&rectToUpdate),
        rectGetHeight(&rectToUpdate),
        buf_full,
        0);

    // Diagnostic sampling for autorun/patchlog runs.
    tile_log_stage_top_pixels("BEFORE_DRAW");

    square_render_floor(&rectToUpdate, elevation);
    tile_log_stage_top_pixels("AFTER_FLOOR");

    obj_render_pre_roof(&rectToUpdate, elevation);
    tile_log_stage_top_pixels("AFTER_PRE_ROOF");

    square_render_roof(&rectToUpdate, elevation);
    tile_log_stage_top_pixels("AFTER_ROOF");

    bounds_render(&rectToUpdate, elevation);

    obj_render_post_roof(&rectToUpdate, elevation);
    tile_log_stage_top_pixels("AFTER_POST_ROOF");

    blit(&rectToUpdate);
}

// 0x49E218
void tile_toggle_roof(bool refresh)
{
    show_roof = 1 - show_roof;

    if (refresh) {
        // NOTE: Uninline.
        tile_refresh_display();
    }
}

// 0x49E250
int tile_roof_visible()
{
    return show_roof;
}

// 0x49E258
int tile_coord(int tile, int* screenX, int* screenY, int elevation)
{
    if (!TILE_IS_VALID(tile)) {
        return -1;
    }

    const int tileColumn = grid_width - 1 - tile % grid_width;
    const int tileRow = tile / grid_width;

    *screenX = tile_offx;
    *screenY = tile_offy;

    const int halfColumnDelta = (tileColumn - tile_x) / -2;
    *screenX += 48 * ((tileColumn - tile_x) / 2);
    *screenY += 12 * halfColumnDelta;

    if (tileColumn & 1) {
        if (tileColumn <= tile_x) {
            *screenX -= 16;
            *screenY += 12;
        } else {
            *screenX += 32;
        }
    }

    const int rowDelta = tileRow - tile_y;
    *screenX += 16 * rowDelta;
    *screenY += 12 * rowDelta;

    return 0;
}

// 0x49E354
int tile_num(int screenX, int screenY, int elevation, bool ignoreBounds)
{
    int x, y;

    int yTileOff = screenY - tile_offy;
    if (yTileOff >= 0) {
        y = yTileOff / 12;
    } else {
        y = (yTileOff + 1) / 12 - 1;
    }

    int xTileOff = screenX - tile_offx - 16 * y;
    int yOffset = yTileOff - (y * 12);

    if (xTileOff >= 0) {
        x = xTileOff / 64;
    } else {
        x = (xTileOff + 1) / 64 - 1;
    }

    int xOffset = xTileOff - (x * 64);

    int tY = x + y;
    int tX = 2 * x;

    if (xOffset >= 32) {
        xOffset -= 32;
        tX++;
    }

    int xTile = tile_x + tX;
    int yTile = tile_y + tY;

    switch (tile_mask[(32 * yOffset) + xOffset]) {
    case 1:
        yTile--;
        break;
    case 2:
        xTile++;
        if (xTile & 1) {
            yTile--;
        }
        break;
    case 3:
        xTile--;
        if (!(xTile & 1)) {
            yTile++;
        }
        break;
    case 4:
        yTile++;
        break;
    default:
        break;
    }

    int xPos = grid_width - 1 - xTile;
    if (ignoreBounds || (xPos >= 0 && xPos < grid_width && yTile >= 0 && yTile < grid_length)) {
        return (grid_width * yTile) + xPos;
    } else {
        return -1;
    }
}

// 0x49E45C
int tile_dist(int tile1, int tile2)
{
    int tile = tile1;
    int distance = 0;

    while (tile != tile2) {
        int dir = tile_dir(tile, tile2);
        tile += dir_tile[(tile % grid_width) & 1][dir];
        distance++;
    }

    return distance;
}

// 0x49E4A0
bool tile_in_front_of(int tile1, int tile2)
{
    int x1, y1;
    tile_coord(tile1, &x1, &y1, 0);

    int x2, y2;
    tile_coord(tile2, &x2, &y2, 0);

    int dx = x2 - x1;
    int dy = y2 - y1;

    return (double)dx <= (double)dy * -4.0;
}

// 0x49E508
bool tile_to_right_of(int tile1, int tile2)
{
    int x1, y1;
    tile_coord(tile1, &x1, &y1, 0);

    int x2, y2;
    tile_coord(tile2, &x2, &y2, 0);

    int dx = x2 - x1;
    int dy = y2 - y1;

    // NOTE: the value below looks like 4/3, which is 0x3FF55555555555,
    // but it's binary value is slightly different: 0x3FF55555555556.
    // This difference plays important role as seen right in the beginning
    // of the game, comparing tiles 17488 (0x4450) and 15288 (0x3BB8).
    return (double)dx <= (double)dy * 1.3333333333333335;
}

// 0x49E570
int tile_num_in_direction(int tile, int rotation, int distance)
{
    int newTile = tile;
    for (int index = 0; index < distance; index++) {
        if (tile_on_edge(newTile)) {
            break;
        }

        int parity = (newTile % grid_width) & 1;
        newTile += dir_tile[parity][rotation];
    }

    return newTile;
}

// 0x49E5C0
int tile_dir(int tile1, int tile2)
{
    int x1, y1;
    tile_coord(tile1, &x1, &y1, 0);

    int x2, y2;
    tile_coord(tile2, &x2, &y2, 0);

    int dy = y2 - y1;
    int dx = x2 - x1;

    if (dx != 0) {
        // Radians -> Degrees
        int raw = (int)trunc(atan2((double)-dy, (double)dx) * 180.0 / M_PI);
        int angle = 360 - (raw + 180) - 90;
        if (angle < 0) {
            angle += 360;
        }

        // Convert from degrees to hex direction.
        angle /= 60;

        if (angle >= ROTATION_COUNT) {
            angle = ROTATION_NW;
        }
        return angle;
    }

    return dy < 0 ? ROTATION_NE : ROTATION_SE;
}

// 0x49E680
int tile_num_beyond(int from, int to, int distance)
{
    if (distance <= 0 || from == to) {
        return from;
    }

    int fromX, fromY;
    tile_coord(from, &fromX, &fromY, 0);
    fromX += 16;
    fromY += 8;

    int toX, toY;
    tile_coord(to, &toX, &toY, 0);
    toX += 16;
    toY += 8;

    const int deltaX = toX - fromX;
    const int deltaY = toY - fromY;

    const int doubledDeltaX = 2 * abs(deltaX);

    int stepX = 0;
    if (deltaX > 0)
        stepX = 1;
    else if (deltaX < 0)
        stepX = -1;

    const int doubledDeltaY = 2 * abs(deltaY);

    int stepY = 0;
    if (deltaY > 0)
        stepY = 1;
    else if (deltaY < 0)
        stepY = -1;

    int currentTile = from;
    int scanX = fromX;
    int scanY = fromY;

    int tilesStepped = 0;

    if (doubledDeltaX > doubledDeltaY) {
        int error = doubledDeltaY - doubledDeltaX / 2;
        while (true) {
            const int tile = tile_num(scanX, scanY, 0);
            if (tile != currentTile) {
                tilesStepped += 1;
                if (tilesStepped == distance || tile_on_edge(tile)) {
                    return tile;
                }

                currentTile = tile;
            }

            if (error >= 0) {
                error -= doubledDeltaX;
                scanY += stepY;
            }

            error += doubledDeltaY;
            scanX += stepX;
        }
    } else {
        int error = doubledDeltaX - doubledDeltaY / 2;
        while (true) {
            const int tile = tile_num(scanX, scanY, 0);
            if (tile != currentTile) {
                tilesStepped += 1;
                if (tilesStepped == distance || tile_on_edge(tile)) {
                    return tile;
                }

                currentTile = tile;
            }

            if (error >= 0) {
                error -= doubledDeltaY;
                scanX += stepX;
            }

            error += doubledDeltaX;
            scanY += stepY;
        }
    }

    assert(false && "Should be unreachable");
}

// 0x49E814
static bool tile_on_edge(int tile)
{
    if (!TILE_IS_VALID(tile)) {
        return false;
    }

    if (tile < grid_width) {
        return true;
    }

    if (tile >= grid_size - grid_width) {
        return true;
    }

    if (tile % grid_width == 0) {
        return true;
    }

    if (tile % grid_width == grid_width - 1) {
        return true;
    }

    return false;
}

// 0x49E874
void tile_enable_scroll_blocking()
{
    scroll_blocking_on = true;
}

// 0x49E880
void tile_disable_scroll_blocking()
{
    scroll_blocking_on = false;
}

// 0x49E88C
bool tile_get_scroll_blocking()
{
    return scroll_blocking_on;
}

// 0x49E894
void tile_enable_scroll_limiting()
{
    scroll_limiting_on = true;
}

// 0x49E8A0
void tile_disable_scroll_limiting()
{
    scroll_limiting_on = false;
}

// 0x49E8AC
bool tile_get_scroll_limiting()
{
    return scroll_limiting_on;
}

// 0x49E8B4
int square_coord(int squareTile, int* coordX, int* coordY, int elevation)
{
    if (squareTile < 0 || squareTile >= square_size) {
        return -1;
    }

    int tileCol = square_width - 1 - squareTile % square_width;
    int tileRow = squareTile / square_width;

    *coordX = square_offx;
    *coordY = square_offy;

    int colDelta = tileCol - square_x;
    *coordX += 48 * colDelta;
    *coordY -= 12 * colDelta;

    int rowDelta = tileRow - square_y;
    *coordX += 32 * rowDelta;
    *coordY += 24 * rowDelta;

    return 0;
}

// 0x49E954
int square_coord_roof(int squareTile, int* screenX, int* screenY, int elevation)
{
    if (squareTile < 0 || squareTile >= square_size) {
        return -1;
    }

    const int tileCol = square_width - 1 - squareTile % square_width;
    const int tileRow = squareTile / square_width;

    *screenX = square_offx;
    *screenY = square_offy;

    const int colDelta = tileCol - square_x;
    *screenX += 48 * colDelta;
    *screenY -= 12 * colDelta;

    const int rowDelta = tileRow - square_y;
    *screenX += 32 * rowDelta;
    *screenY += 24 * rowDelta - 96;

    return 0;
}

// 0x49E9F8
int square_num(int screenX, int screenY, int elevation)
{
    int coordX, coordY;

    square_xy(screenX, screenY, elevation, &coordX, &coordY);

    if (coordX >= 0 && coordX < square_width && coordY >= 0 && coordY < square_length) {
        return coordX + square_width * coordY;
    }

    return -1;
}

// 0x49EA40
int square_num_roof(int screenX, int screenY, int elevation)
{
    int x, y;

    square_xy_roof(screenX, screenY, elevation, &x, &y);

    if (x >= 0 && x < square_width && y >= 0 && y < square_length) {
        return x + square_width * y;
    }

    return -1;
}

// 0x49EA88
void square_xy(int screenX, int screenY, int elevation, int* coordX, int* coordY)
{
    const int dx = screenX - square_offx;
    const int dy = screenY - square_offy - 12;

    const int numX = 3 * dx - 4 * dy;
    *coordX = numX >= 0 ? (numX / 192) : ((numX + 1) / 192 - 1);

    const int numY = 4 * dy + dx;
    *coordY = numY >= 0 ? (numY / 128) : ((numY + 1) / 128 - 1);

    *coordX += square_x;
    *coordY += square_y;

    *coordX = square_width - 1 - *coordX;
}

// 0x49EB30
void square_xy_roof(int screenX, int screenY, int elevation, int* coordX, int* coordY)
{
    const int dx = screenX - square_offx;
    const int dy = screenY + 96 - square_offy - 12;

    const int numX = 3 * dx - 4 * dy;
    *coordX = (numX >= 0) ? (numX / 192) : ((numX + 1) / 192 - 1);

    const int numY = 4 * dy + dx;
    *coordY = numY >= 0 ? (numY / 128) : ((numY + 1) / 128 - 1);

    *coordX += square_x;
    *coordY += square_y;

    *coordX = square_width - 1 - *coordX;
}

// 0x49EBDC
void square_render_roof(Rect* rect, int elevation)
{
    if (!show_roof) {
        return;
    }

    int temp;
    int minX, minY;
    int maxX, maxY;

    // CE: Constrain rect to tile bounds so that we don't draw outside.
    Rect constrainedRect = *rect;
    if (tile_inside_bound(&constrainedRect) != 0) {
        return;
    }

    square_xy_roof(constrainedRect.ulx, constrainedRect.uly, elevation, &temp, &minY);
    square_xy_roof(constrainedRect.lrx, constrainedRect.uly, elevation, &minX, &temp);
    square_xy_roof(constrainedRect.ulx, constrainedRect.lry, elevation, &maxX, &temp);
    square_xy_roof(constrainedRect.lrx, constrainedRect.lry, elevation, &temp, &maxY);

    if (minX < 0) {
        minX = 0;
    }

    if (minX >= square_width) {
        minX = square_width - 1;
    }

    if (minY < 0) {
        minY = 0;
    }

    // FIXME: Probably a bug - testing X, then changing Y.
    if (minX >= square_length) {
        minY = square_length - 1;
    }

    int light = light_get_ambient();

    int baseSquareTile = square_width * minY;

    for (int y = minY; y <= maxY; y++) {
        for (int x = minX; x <= maxX; x++) {
            int squareTile = baseSquareTile + x;
            int frmId = squares[elevation]->field_0[squareTile];
            frmId >>= 16;
            if ((((frmId & 0xF000) >> 12) & 0x01) == 0) {
                int fid = art_id(OBJ_TYPE_TILE, frmId & 0xFFF, 0, 0, 0);
                if (fid != art_id(OBJ_TYPE_TILE, 1, 0, 0, 0)) {
                    int screenX;
                    int screenY;
                    square_coord_roof(squareTile, &screenX, &screenY, elevation);
                    roof_draw(fid, screenX, screenY, &constrainedRect, light);
                }
            }
        }
        baseSquareTile += square_width;
    }
}

// 0x49EDC0
static void roof_fill_on(int x, int y, int elevation)
{
    if (x >= 0 && x < square_width && y >= 0 && y < square_length) {
        int squareTileIndex = square_width * y + x;
        int squareTile = squares[elevation]->field_0[squareTileIndex];
        int roof = (squareTile >> 16) & 0xFFFF;

        int id = roof & 0xFFF;
        if (art_id(OBJ_TYPE_TILE, id, 0, 0, 0) != art_id(OBJ_TYPE_TILE, 1, 0, 0, 0)) {
            int flag = (roof & 0xF000) >> 12;
            if ((flag & 0x01) != 0) {
                flag &= ~0x01;

                squares[elevation]->field_0[squareTileIndex] = (squareTile & 0xFFFF) | (((flag << 12) | id) << 16);

                roof_fill_on(x - 1, y, elevation);
                roof_fill_on(x + 1, y, elevation);
                roof_fill_on(x, y - 1, elevation);
                roof_fill_on(x, y + 1, elevation);
            }
        }
    }
}

// 0x49EEC4
void tile_fill_roof(int x, int y, int elevation, bool on)
{
    if (on) {
        roof_fill_on(x, y, elevation);
    } else {
        roof_fill_off(x, y, elevation);
    }
}

// 0x49EECC
static void roof_fill_off(int x, int y, int elevation)
{
    if (x >= 0 && x < square_width && y >= 0 && y < square_length) {
        int squareTileIndex = square_width * y + x;
        int squareTile = squares[elevation]->field_0[squareTileIndex];
        int roof = (squareTile >> 16) & 0xFFFF;

        int id = roof & 0xFFF;
        if (art_id(OBJ_TYPE_TILE, id, 0, 0, 0) != art_id(OBJ_TYPE_TILE, 1, 0, 0, 0)) {
            int flag = (roof & 0xF000) >> 12;
            if ((flag & 0x03) == 0) {
                flag |= 0x01;

                squares[elevation]->field_0[squareTileIndex] = (squareTile & 0xFFFF) | (((flag << 12) | id) << 16);

                roof_fill_off(x - 1, y, elevation);
                roof_fill_off(x + 1, y, elevation);
                roof_fill_off(x, y - 1, elevation);
                roof_fill_off(x, y + 1, elevation);
            }
        }
    }
}

// 0x49EFD0
static void roof_draw(int fid, int x, int y, Rect* rect, int light)
{
    CacheEntry* tileFrmHandle;
    Art* tileFrm = art_ptr_lock(fid, &tileFrmHandle);
    if (tileFrm == NULL) {
        return;
    }

    int tileWidth = art_frame_width(tileFrm, 0, 0);
    int tileHeight = art_frame_length(tileFrm, 0, 0);

    Rect tileRect;
    tileRect.ulx = x;
    tileRect.uly = y;
    tileRect.lrx = x + tileWidth - 1;
    tileRect.lry = y + tileHeight - 1;

    if (rect_inside_bound(&tileRect, rect, &tileRect) == 0) {
        unsigned char* tileFrmBuffer = art_frame_data(tileFrm, 0, 0);
        tileFrmBuffer += tileWidth * (tileRect.uly - y) + (tileRect.ulx - x);

        CacheEntry* eggFrmHandle;
        Art* eggFrm = art_ptr_lock(obj_egg->fid, &eggFrmHandle);
        if (eggFrm != NULL) {
            int eggWidth = art_frame_width(eggFrm, 0, 0);
            int eggHeight = art_frame_length(eggFrm, 0, 0);

            int eggScreenX, eggScreenY;
            tile_coord(obj_egg->tile, &eggScreenX, &eggScreenY, obj_egg->elevation);

            eggScreenX += 16;
            eggScreenY += 8;

            eggScreenX += eggFrm->xOffsets[0];
            eggScreenY += eggFrm->yOffsets[0];

            eggScreenX += obj_egg->x;
            eggScreenY += obj_egg->y;

            Rect eggRect;
            eggRect.ulx = eggScreenX - eggWidth / 2;
            eggRect.uly = eggScreenY - eggHeight + 1;
            eggRect.lrx = eggRect.ulx + eggWidth - 1;
            eggRect.lry = eggScreenY;

            obj_egg->sx = eggRect.ulx;
            obj_egg->sy = eggRect.uly;

            Rect intersectedRect;
            if (rect_inside_bound(&eggRect, &tileRect, &intersectedRect) == 0) {
                Rect rects[4];

                rects[0].ulx = tileRect.ulx;
                rects[0].uly = tileRect.uly;
                rects[0].lrx = tileRect.lrx;
                rects[0].lry = intersectedRect.uly - 1;

                rects[1].ulx = tileRect.ulx;
                rects[1].uly = intersectedRect.uly;
                rects[1].lrx = intersectedRect.ulx - 1;
                rects[1].lry = intersectedRect.lry;

                rects[2].ulx = intersectedRect.lrx + 1;
                rects[2].uly = intersectedRect.uly;
                rects[2].lrx = tileRect.lrx;
                rects[2].lry = intersectedRect.lry;

                rects[3].ulx = tileRect.ulx;
                rects[3].uly = intersectedRect.lry + 1;
                rects[3].lrx = tileRect.lrx;
                rects[3].lry = tileRect.lry;

                for (int i = 0; i < 4; i++) {
                    Rect* cr = &(rects[i]);
                    if (cr->ulx <= cr->lrx && cr->uly <= cr->lry) {
                        dark_trans_buf_to_buf(tileFrmBuffer + tileWidth * (cr->uly - tileRect.uly) + (cr->ulx - tileRect.ulx),
                            cr->lrx - cr->ulx + 1,
                            cr->lry - cr->uly + 1,
                            tileWidth,
                            buf,
                            cr->ulx,
                            cr->uly,
                            buf_full,
                            light);
                    }
                }

                unsigned char* eggBuf = art_frame_data(eggFrm, 0, 0);
                intensity_mask_buf_to_buf(tileFrmBuffer + tileWidth * (intersectedRect.uly - tileRect.uly) + (intersectedRect.ulx - tileRect.ulx),
                    intersectedRect.lrx - intersectedRect.ulx + 1,
                    intersectedRect.lry - intersectedRect.uly + 1,
                    tileWidth,
                    buf + buf_full * intersectedRect.uly + intersectedRect.ulx,
                    buf_full,
                    eggBuf + eggWidth * (intersectedRect.uly - eggRect.uly) + (intersectedRect.ulx - eggRect.ulx),
                    eggWidth,
                    light);
            } else {
                dark_trans_buf_to_buf(tileFrmBuffer, tileRect.lrx - tileRect.ulx + 1, tileRect.lry - tileRect.uly + 1, tileWidth, buf, tileRect.ulx, tileRect.uly, buf_full, light);
            }

            art_ptr_unlock(eggFrmHandle);
        }
    }

    art_ptr_unlock(tileFrmHandle);
}

// 0x49F3EC
void square_render_floor(Rect* rect, int elevation)
{
    int temp;
    int minX, minY;
    int maxX, maxY;

    // CE: Constrain rect to tile bounds so that we don't draw outside.
    Rect constrainedRect = *rect;
    if (tile_inside_bound(&constrainedRect) != 0) {
        return;
    }

    square_xy(constrainedRect.ulx, constrainedRect.uly, elevation, &temp, &minY);
    square_xy(constrainedRect.lrx, constrainedRect.uly, elevation, &minX, &temp);
    square_xy(constrainedRect.ulx, constrainedRect.lry, elevation, &maxX, &temp);
    square_xy(constrainedRect.lrx, constrainedRect.lry, elevation, &temp, &maxY);

    if (minX < 0) {
        minX = 0;
    }

    if (minX >= square_width) {
        minX = square_width - 1;
    }

    if (minY < 0) {
        minY = 0;
    }

    if (minX >= square_length) {
        minY = square_length - 1;
    }

    light_get_ambient();

    int baseSquareTile = square_width * minY;

    long drawn_tiles = 0;
    long drawn_top_tiles = 0;
    int window_h = buf_length;
    int ui_h = 120;
    int top_h = window_h - ui_h;
    for (int y = minY; y <= maxY; y++) {
        for (int x = minX; x <= maxX; x++) {
            int squareTile = baseSquareTile + x;
            int frmId = squares[elevation]->field_0[squareTile];
            if ((((frmId & 0xF000) >> 12) & 0x01) == 0) {
                int tileScreenX;
                int tileScreenY;
                square_coord(squareTile, &tileScreenX, &tileScreenY, elevation);
                int fid = art_id(OBJ_TYPE_TILE, frmId & 0xFFF, 0, 0, 0);
                floor_draw(fid, tileScreenX, tileScreenY, &constrainedRect);
                drawn_tiles++;
                if (tileScreenY < top_h) {
                    drawn_top_tiles++;
                }
            }
        }
        baseSquareTile += square_width;
    }
}

// 0x49F5B4
bool square_roof_intersect(int x, int y, int elevation)
{
    if (!show_roof) {
        return false;
    }

    bool result = false;

    int tileX, tileY;
    square_xy_roof(x, y, elevation, &tileX, &tileY);

    TileData* ptr = squares[elevation];
    int idx = square_width * tileY + tileX;
    int upper = ptr->field_0[square_width * tileY + tileX] >> 16;
    int fid = art_id(OBJ_TYPE_TILE, upper & 0xFFF, 0, 0, 0);
    if (fid != art_id(OBJ_TYPE_TILE, 1, 0, 0, 0)) {
        if ((((upper & 0xF000) >> 12) & 1) == 0) {
            int fid = art_id(OBJ_TYPE_TILE, upper & 0xFFF, 0, 0, 0);
            CacheEntry* handle;
            Art* art = art_ptr_lock(fid, &handle);
            if (art != NULL) {
                unsigned char* data = art_frame_data(art, 0, 0);
                if (data != NULL) {
                    int v18;
                    int v17;
                    square_coord_roof(idx, &v18, &v17, elevation);

                    int width = art_frame_width(art, 0, 0);
                    if (data[width * (y - v17) + x - v18] != 0) {
                        result = true;
                    }
                }
                art_ptr_unlock(handle);
            }
        }
    }

    return result;
}

// 0x49F900
void grid_toggle()
{
    show_grid = 1 - show_grid;
}

// 0x49F918
void grid_on()
{
    show_grid = 1;
}

// 0x49F924
void grid_off()
{
    show_grid = 0;
}

// 0x49F930
int get_grid_flag()
{
    return show_grid;
}

// 0x49F938
void grid_render(Rect* rect, int elevation)
{
    if (!show_grid) {
        return;
    }

    for (int y = rect->uly - 12; y < rect->lry + 12; y += 6) {
        for (int x = rect->ulx - 32; x < rect->lrx + 32; x += 16) {
            int tile = tile_num(x, y, elevation);
            draw_grid(tile, elevation, rect);
        }
    }
}

// 0x49F990
void grid_draw(int tile, int elevation)
{
    Rect rect;

    tile_coord(tile, &(rect.ulx), &(rect.uly), elevation);

    rect.lrx = rect.ulx + 32 - 1;
    rect.lry = rect.uly + 16 - 1;
    if (rect_inside_bound(&rect, &buf_rect, &rect) != -1) {
        draw_grid(tile, elevation, &rect);
        blit(&rect);
    }
}

// 0x49F9EC
void draw_grid(int tile, int elevation, Rect* rect)
{
    if (tile == -1) {
        return;
    }

    int x, y;
    tile_coord(tile, &x, &y, elevation);

    Rect r;
    r.ulx = x;
    r.uly = y;
    r.lrx = x + 32 - 1;
    r.lry = y + 16 - 1;

    if (rect_inside_bound(&r, rect, &r) == -1) {
        return;
    }

    if (obj_blocking_at(NULL, tile, elevation) != NULL) {
        trans_buf_to_buf(tile_grid_blocked + 32 * (r.uly - y) + (r.ulx - x),
            r.lrx - r.ulx + 1,
            r.lry - r.uly + 1,
            32,
            buf + buf_full * r.uly + r.ulx,
            buf_full);
        return;
    }

    if (obj_occupied(tile, elevation)) {
        trans_buf_to_buf(tile_grid_occupied + 32 * (r.uly - y) + (r.ulx - x),
            r.lrx - r.ulx + 1,
            r.lry - r.uly + 1,
            32,
            buf + buf_full * r.uly + r.ulx,
            buf_full);
        return;
    }

    translucent_trans_buf_to_buf(tile_grid_occupied + 32 * (r.uly - y) + (r.ulx - x),
        r.lrx - r.ulx + 1,
        r.lry - r.uly + 1,
        32,
        buf + buf_full * r.uly + r.ulx,
        0,
        0,
        buf_full,
        wallBlendTable,
        commonGrayTable);
}

// 0x49FB64
void floor_draw(int fid, int x, int y, Rect* rect)
{
    floor_draw_calls++;
    if (art_get_disable(FID_TYPE(fid)) != 0) {
        floor_draw_skipped++;
        return;
    }

    CacheEntry* cacheEntry;
    Art* art = art_ptr_lock(fid, &cacheEntry);
    if (art == NULL) {
        floor_draw_art_null++;
        return;
    }
    floor_draw_ok++;

    int elev = map_elevation;
    int left = rect->ulx;
    int top = rect->uly;
    int width = rect->lrx - rect->ulx + 1;
    int height = rect->lry - rect->uly + 1;
    int frameWidth;
    int frameHeight;
    int tile;
    int v76;
    int v77;
    int v78;
    int v79;

    int savedX = x;
    int savedY = y;

    // Diagnostics for autorun/patchlog: pre/post non-zero pixel counts.
    long pre_non_zero = 0;
    bool tile_log_enabled = false;
    bool tile_is_top = false;

    if (left < 0) {
        left = 0;
    }

    if (top < 0) {
        top = 0;
    }

    if (left + width > buf_width) {
        width = buf_width - left;
    }

    if (top + height > buf_length) {
        height = buf_length - top;
    }

    if (x >= buf_width || x > rect->lrx || y >= buf_length || y > rect->lry) goto out;

    frameWidth = art_frame_width(art, 0, 0);
    frameHeight = art_frame_length(art, 0, 0);

    if (left < x) {
        v79 = 0;
        int v12 = left + width;
        v77 = frameWidth + x <= v12 ? frameWidth : v12 - x;
    } else {
        v79 = left - x;
        x = left;
        v77 = frameWidth - v79;
        if (v77 > width) {
            v77 = width;
        }
    }

    if (top < y) {
        int v14 = height + top;
        v78 = 0;
        v76 = frameHeight + y <= v14 ? frameHeight : v14 - y;
    } else {
        v78 = top - y;
        y = top;
        v76 = frameHeight - v78;
        if (v76 > height) {
            v76 = height;
        }
    }

    if (v77 <= 0 || v76 <= 0) goto out;

    tile = tile_num(savedX, savedY + 13, map_elevation);
    if (tile == -1) {
        floor_draw_tile_fail++;
        unsigned char* frame_data = art_frame_data(art, 0, 0);
        dark_trans_buf_to_buf(frame_data + frameWidth * v78 + v79,
            v77,
            v76,
            frameWidth,
            buf,
            x,
            y,
            buf_full,
            light_get_ambient());
        goto out;
    }
    {
        int parity = tile & 1;
        int ambientIntensity = light_get_ambient();
        for (int i = 0; i < 10; i++) {
            // NOTE: Calls `light_get_tile` twice.
            verticies[i].intensity = std::max(light_get_tile(elev, tile + verticies[i].tileOffsets[parity]), ambientIntensity);
        }

        int v23 = 0;
        for (int i = 0; i < 9; i++) {
            if (verticies[i + 1].intensity != verticies[i].intensity) {
                break;
            }

            v23++;
        }

        if (v23 == 9) {
            unsigned char* frame_data = art_frame_data(art, 0, 0);
            dark_trans_buf_to_buf(frame_data + frameWidth * v78 + v79, v77, v76, frameWidth, buf, x, y, buf_full, verticies[0].intensity);
            goto out;
        }

        for (int i = 0; i < 5; i++) {
            RightsideUpTriangle* triangle = &(rightside_up_triangles[i]);
            int v32 = verticies[triangle->vertex2].intensity;
            int v33 = verticies[triangle->vertex2].offset;
            int v34 = verticies[triangle->vertex1].intensity - verticies[triangle->vertex0].intensity;
            // TODO: Probably wrong.
            int v35 = v34 / 32;
            int v36 = (verticies[triangle->vertex0].intensity - v32) / 13;
            int* v37 = &(intensity_map[v33]);
            if (v35 != 0) {
                if (v36 != 0) {
                    for (int i = 0; i < 13; i++) {
                        int v41 = v32;
                        int v42 = rightside_up_table[i].length;
                        v37 += rightside_up_table[i].offset;
                        for (int j = 0; j < v42; j++) {
                            *v37++ = v41;
                            v41 += v35;
                        }
                        v32 += v36;
                    }
                } else {
                    for (int i = 0; i < 13; i++) {
                        int v38 = v32;
                        int v39 = rightside_up_table[i].length;
                        v37 += rightside_up_table[i].offset;
                        for (int j = 0; j < v39; j++) {
                            *v37++ = v38;
                            v38 += v35;
                        }
                    }
                }
            } else {
                if (v36 != 0) {
                    for (int i = 0; i < 13; i++) {
                        int v46 = rightside_up_table[i].length;
                        v37 += rightside_up_table[i].offset;
                        for (int j = 0; j < v46; j++) {
                            *v37++ = v32;
                        }
                        v32 += v36;
                    }
                } else {
                    for (int i = 0; i < 13; i++) {
                        int v44 = rightside_up_table[i].length;
                        v37 += rightside_up_table[i].offset;
                        for (int j = 0; j < v44; j++) {
                            *v37++ = v32;
                        }
                    }
                }
            }
        }

        for (int i = 0; i < 5; i++) {
            UpsideDownTriangle* triangle = &(upside_down_triangles[i]);
            int v50 = verticies[triangle->vertex0].intensity;
            int v51 = verticies[triangle->vertex0].offset;
            int v52 = verticies[triangle->vertex2].intensity - v50;
            // TODO: Probably wrong.
            int v53 = v52 / 32;
            int v54 = (verticies[triangle->vertex1].intensity - v50) / 13;
            int* v55 = &(intensity_map[v51]);
            if (v53 != 0) {
                if (v54 != 0) {
                    for (int i = 0; i < 13; i++) {
                        int v59 = v50;
                        int v60 = upside_down_table[i].length;
                        v55 += upside_down_table[i].offset;
                        for (int j = 0; j < v60; j++) {
                            *v55++ = v59;
                            v59 += v53;
                        }
                        v50 += v54;
                    }
                } else {
                    for (int i = 0; i < 13; i++) {
                        int v56 = v50;
                        int v57 = upside_down_table[i].length;
                        v55 += upside_down_table[i].offset;
                        for (int j = 0; j < v57; j++) {
                            *v55++ = v56;
                            v56 += v53;
                        }
                    }
                }
            } else {
                if (v54 != 0) {
                    for (int i = 0; i < 13; i++) {
                        int v64 = upside_down_table[i].length;
                        v55 += upside_down_table[i].offset;
                        for (int j = 0; j < v64; j++) {
                            *v55++ = v50;
                        }
                        v50 += v54;
                    }
                } else {
                    for (int i = 0; i < 13; i++) {
                        int v62 = upside_down_table[i].length;
                        v55 += upside_down_table[i].offset;
                        for (int j = 0; j < v62; j++) {
                            *v55++ = v50;
                        }
                    }
                }
            }
        }

        unsigned char* v66 = buf + buf_full * y + x;
        unsigned char* v67 = art_frame_data(art, 0, 0) + frameWidth * v78 + v79;
        int* v68 = &(intensity_map[160 + 80 * v78]) + v79;
        int v86 = frameWidth - v77;
        int v85 = buf_full - v77;
        int v87 = 80 - v77;

        while (--v76 != -1) {
            for (int kk = 0; kk < v77; kk++) {
                if (*v67 != 0) {
                    *v66 = intensityColorTable[*v67][*v68 >> 9];
                }
                v67++;
                v68++;
                v66++;
            }
            v66 += v85;
            v68 += v87;
            v67 += v86;
        }
    }

out:

    if (tile_log_enabled && tile_is_top) {
        long post_non_zero = 0;
        for (int yy = y; yy < y + v76; yy++) {
            if (yy < 0 || yy >= buf_length) {
                continue;
            }
            unsigned char* row = buf + buf_full * yy;
            for (int xx = x; xx < x + v77; xx++) {
                if (xx < 0 || xx >= buf_width) {
                    continue;
                }
                post_non_zero += (row[xx] != 0);
            }
        }
    }

    art_ptr_unlock(cacheEntry);
}

// 0x4A01CC
int tile_make_line(int from, int to, int* tiles, int tilesCapacity)
{
    if (tilesCapacity <= 1) {
        return 0;
    }

    int count = 0;

    int fromX, fromY;
    tile_coord(from, &fromX, &fromY, map_elevation);
    fromX += 16;
    fromY += 8;

    int toX, toY;
    tile_coord(to, &toX, &toY, map_elevation);
    toX += 16;
    toY += 8;

    tiles[count++] = from;

    int stepX;
    const int deltaX = toX - fromX;
    if (deltaX > 0)
        stepX = 1;
    else if (deltaX < 0)
        stepX = -1;
    else
        stepX = 0;

    int stepY;
    const int deltaY = toY - fromY;
    if (deltaY > 0)
        stepY = 1;
    else if (deltaY < 0)
        stepY = -1;
    else
        stepY = 0;

    const int doubledDeltaX = 2 * abs(toX - fromX);
    const int doubledDeltaY = 2 * abs(toY - fromY);

    int scanX = fromX;
    int scanY = fromY;

    if (doubledDeltaX <= doubledDeltaY) {
        int error = doubledDeltaX - doubledDeltaY / 2;
        while (true) {
            const int tile = tile_num(scanX, scanY, map_elevation);
            tiles[count] = tile;

            if (tile == to) {
                count++;
                break;
            }

            if (tile != tiles[count - 1] && (count == 1 || tile != tiles[count - 2])) {
                count++;
                if (count == tilesCapacity) {
                    break;
                }
            }

            if (scanY == toY) {
                break;
            }

            if (error >= 0) {
                scanX += stepX;
                error -= doubledDeltaY;
            }

            error += doubledDeltaX;
            scanY += stepY;
        }
    } else {
        int error = doubledDeltaY - doubledDeltaX / 2;
        while (true) {
            const int tile = tile_num(scanX, scanY, map_elevation);
            tiles[count] = tile;

            if (tile == to) {
                count++;
                break;
            }

            if (tile != tiles[count - 1] && (count == 1 || tile != tiles[count - 2])) {
                count++;
                if (count == tilesCapacity) {
                    break;
                }
            }

            if (scanX == toX) {
                return count;
            }

            if (error >= 0) {
                scanY += stepY;
                error -= doubledDeltaX;
            }

            error += doubledDeltaY;
            scanX += stepX;
        }
    }

    return count;
}

// 0x4A03C4
int tile_scroll_to(int tile, int flags)
{
    if (tile == tile_center_tile) {
        return -1;
    }

    const int oldCenterTile = tile_center_tile;

    int lineTiles[200];
    const int lineCount = tile_make_line(tile_center_tile, tile, lineTiles, 200);
    if (lineCount == 0) {
        return -1;
    }

    int stepIndex = 1;
    for (; stepIndex < lineCount; stepIndex++) {
        if (tile_set_center(lineTiles[stepIndex], 0) == -1) {
            break;
        }
    }

    int result = 0;
    if ((flags & 0x01) != 0) {
        if (stepIndex != lineCount) {
            tile_set_center(oldCenterTile, 0);
            result = -1;
        }
    }

    if ((flags & 0x02) != 0) {
        // NOTE: Uninline.
        tile_refresh_display();
    }

    return result;
}

static Rect tile_bounds_rect;
static int tile_bounds_left_off;
static int tile_bounds_top_off;
static int tile_bounds_right_off;
static int tile_bounds_bottom_off;

void tile_update_bounds_base()
{
    int min_x = INT_MAX;
    int min_y = INT_MAX;
    int max_x = INT_MIN;
    int max_y = INT_MIN;

    // Determine bounding rectangle of scroll blocking objects.
    for (int tile = 0; tile < grid_size; tile++) {
        if (obj_scroll_blocking_at(tile, map_elevation) == 0) {
            int x, y;
            tile_coord(tile, &x, &y, map_elevation);
            x += 16;
            y += 8;

            if (x < min_x) {
                min_x = x;
            }

            if (y < min_y) {
                min_y = y;
            }

            if (x > max_x) {
                max_x = x;
            }

            if (y > max_y) {
                max_y = y;
            }
        }
    }

    // Translate bounding rectangle in screen coordinates (which are relative
    // to screen center tile) to offsets from reference tile (geometric center
    // of the map).

    // If no scroll-blocking objects were found, min/max bounds will be left
    // at sentinels (INT_MAX/INT_MIN). In that case, use a very wide default
    // bounding box so tiles are considered inside bounds (i.e., no blockers).
    if (min_x == INT_MAX || min_y == INT_MAX || max_x == INT_MIN || max_y == INT_MIN) {
        min_x = -1000000;
        min_y = -1000000;
        max_x = 1000000;
        max_y = 1000000;
    }

    int geometric_center_x;
    int geometric_center_y;
    tile_coord(20100, &geometric_center_x, &geometric_center_y, map_elevation);
    geometric_center_x += 16;
    geometric_center_y += 8;

    tile_bounds_left_off = min_x - geometric_center_x;
    tile_bounds_top_off = min_y - geometric_center_y;
    tile_bounds_right_off = max_x - geometric_center_x;
    tile_bounds_bottom_off = max_y - geometric_center_y;
}

void tile_update_bounds_rect()
{
    // Translate offsets from reference tile to screen coordinates.

    int geometric_center_x;
    int geometric_center_y;
    tile_coord(20100, &geometric_center_x, &geometric_center_y, map_elevation);
    geometric_center_x += 16;
    geometric_center_y += 8;

    tile_bounds_rect.ulx = tile_bounds_left_off + geometric_center_x;
    tile_bounds_rect.uly = tile_bounds_top_off + geometric_center_y;
    tile_bounds_rect.lrx = tile_bounds_right_off + geometric_center_x;
    tile_bounds_rect.lry = tile_bounds_bottom_off + geometric_center_y;

    // The bounding rectangle' corners are centers from scroll blocking objects.
    // Since we're dealing with hex map where each row is shifted, we have two
    // sets of blockers on each edge - to handle odd and even rows. Depending
    // on scroll blockers location we can either have center tile to "touch"
    // one scroll blocker or be "surrounded" by three of them. This requires
    // bounds to be multiple of scroll steps.

    int tile_center_x, tile_center_y;
    tile_coord(tile_center_tile, &tile_center_x, &tile_center_y, map_elevation);
    tile_center_x += 16;
    tile_center_y += 8;

    tile_bounds_rect.ulx -= (tile_bounds_rect.ulx - tile_center_x) % 32;
    tile_bounds_rect.uly -= (tile_bounds_rect.uly - tile_center_y) % 24;
    tile_bounds_rect.lrx -= (tile_bounds_rect.lrx - tile_center_x) % 32;
    tile_bounds_rect.lry -= (tile_bounds_rect.lry - tile_center_y) % 24;

    // Scroll blocker itself cannot become center tile,
    // so inset bounds for one full tile size.
    tile_bounds_rect.ulx += 32;
    tile_bounds_rect.uly += 16;
    tile_bounds_rect.lrx -= 32;
    tile_bounds_rect.lry -= 16;

    // Scroll blockers where placed for 640x480 resolution, which means
    // visible rect is half of than amount in each direction.
    tile_bounds_rect.ulx -= 640 / 2;
    tile_bounds_rect.uly -= (480 - 100) / 2;
    tile_bounds_rect.lrx += 640 / 2;
    tile_bounds_rect.lry += (480 - 100) / 2;

    // Adjust for vertical layout.
    tile_bounds_rect.uly += 8;
    tile_bounds_rect.lry -= 8;

    // Decrement one px to make sure rect is what engine expects it to be.
    tile_bounds_rect.lrx -= 1;
    tile_bounds_rect.lry -= 1;
}

int tile_inside_bound(Rect* rect)
{
    return rect_inside_bound(rect, &tile_bounds_rect, rect);
}

bool tile_point_inside_bound(int x, int y)
{
    return x >= tile_bounds_rect.ulx && x <= tile_bounds_rect.lrx
        && y >= tile_bounds_rect.uly && y <= tile_bounds_rect.lry;
}

void bounds_render(Rect* rect, int elevation)
{
    constexpr int kShadowSize = 16;

    Rect edge;

    // Left.
    edge.ulx = tile_bounds_rect.ulx;
    edge.uly = tile_bounds_rect.uly;
    edge.lrx = tile_bounds_rect.ulx + kShadowSize;
    edge.lry = tile_bounds_rect.lry;
    if (rect_inside_bound(&edge, rect, &edge) == 0) {
        for (int y = edge.uly; y <= edge.lry; y++) {
            unsigned char* dest = buf + buf_full * y + edge.ulx;
            int step = edge.ulx - tile_bounds_rect.ulx;
            for (int x = edge.ulx; x <= edge.lrx; x++) {
                unsigned char color = *dest;
                *dest++ = intensityColorTable[color][step * 128 / kShadowSize];
                step++;
            }
        }
    }

    // Top.
    edge.ulx = tile_bounds_rect.ulx;
    edge.uly = tile_bounds_rect.uly;
    edge.lrx = tile_bounds_rect.lrx;
    edge.lry = tile_bounds_rect.uly + kShadowSize;
    if (rect_inside_bound(&edge, rect, &edge) == 0) {
        int step = edge.uly - tile_bounds_rect.uly;
        for (int y = edge.uly; y <= edge.lry; y++) {
            unsigned char* dest = buf + buf_full * y + edge.ulx;
            for (int x = edge.ulx; x <= edge.lrx; x++) {
                unsigned char color = *dest;
                *dest++ = intensityColorTable[color][step * 128 / kShadowSize];
            }
            step++;
        }
    }

    // Right.
    edge.ulx = tile_bounds_rect.lrx - kShadowSize;
    edge.uly = tile_bounds_rect.uly;
    edge.lrx = tile_bounds_rect.lrx;
    edge.lry = tile_bounds_rect.lry;
    if (rect_inside_bound(&edge, rect, &edge) == 0) {
        for (int y = edge.uly; y <= edge.lry; y++) {
            unsigned char* dest = buf + buf_full * y + edge.lrx;
            int step = tile_bounds_rect.lrx - edge.lrx;
            for (int x = edge.lrx; x >= edge.ulx; x--) {
                unsigned char color = *dest;
                *dest-- = intensityColorTable[color][step * 128 / kShadowSize];
                step++;
            }
        }
    }

    // Bottom.
    edge.ulx = tile_bounds_rect.ulx;
    edge.uly = tile_bounds_rect.lry - kShadowSize;
    edge.lrx = tile_bounds_rect.lrx;
    edge.lry = tile_bounds_rect.lry;
    if (rect_inside_bound(&edge, rect, &edge) == 0) {
        int step = tile_bounds_rect.lry - edge.lry;
        for (int y = edge.lry; y >= edge.uly; y--) {
            unsigned char* dest = buf + buf_full * y + edge.ulx;
            for (int x = edge.ulx; x <= edge.lrx; x++) {
                unsigned char color = *dest;
                *dest++ = intensityColorTable[color][step * 128 / kShadowSize];
            }
            step++;
        }
    }
}

} // namespace fallout

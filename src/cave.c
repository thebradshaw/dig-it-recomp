// The menu's cave, made wider. The menu is a cave 640 wide with two boards in
// it, each made to fill a 320 wide screen. For the wide view the boards move
// apart so that each has a whole screen to itself, and the cave goes on between
// and beyond them. The new parts are put together from pieces of the cave
// itself: rocks and stalactites that no board covers are laid next to each
// other, each cut out along the line where it differs least from what is
// already there, and the path then runs on in front of them.
//
// Nothing is copied: this works out, for every place in the wide cave, which
// place of the original is drawn there.
#include <stdlib.h>
#include "enhance.h"

enum {
    CAVE = 640, SIDE = CAVE_SIDE, GAP = CAVE_GAP,
    CUT = 345,                                          // the second board begins here, and the cave is opened
    ON = 274,                                           // the first board ends here; beyond the gap the cave goes on from here
    MIDDLE = 78,                                        // rows above this belong to the ceiling, the others to the floor
    END = CAVE + GAP,
    RIGHT = CAVE_WIDTH - SIDE,                          // the first column that is never seen
};

static struct { s16 x, y; } from[VIEW_H][CAVE_WIDTH];
static u8 near_pic[VIEW_H][CAVE];

#define AT(x, y) from[y][(x) + SIDE]

// How different two places of the original look. The colours of the rock and of
// the path are two ramps next to each other, so their numbers can be compared.
static int apart(int ax, int ay, int bx, int by) {
    int a = !near_pic[ay][ax], b = !near_pic[by][bx];              // the background shows there
    return a && b ? 0 : a != b ? 40 : abs(near_pic[ay][ax] - near_pic[by][bx]) + 1;
}

typedef struct {
    s16 first, last;            // columns of the wide cave it covers, 0 being the first one of the original
    s16 at, step;               // the column of the original that comes first, and 1, or -1 to turn it around
    s16 down;                   // how much lower it is than in the original
    s16 left, right;            // how many of its columns may be cut away to fit what is there
} Piece;

// Lays rows top to bottom - 1 of a piece over what is there.
static void lay(const Piece *p, int top, int bottom) {
    static s16 edge[2][VIEW_H];
    for (int side = 0; side < 2; side++) {
        int n = side ? p->right : p->left, start = side ? p->last + 1 - n : p->first;
        if (!n) {
            for (int y = top; y < bottom; y++) edge[side][y] = side ? p->last : p->first;
            continue;
        }
        static int cost[VIEW_H][64];
        for (int y = top; y < bottom; y++)
            for (int i = 0; i < n; i++) {
                int x = start + i, sy = y - p->down, best = 0;
                sy = sy < 0 ? 0 : sy >= VIEW_H ? VIEW_H - 1 : sy;
                if (y > top) {
                    best = cost[y - 1][i];
                    for (int k = i - 2; k <= i + 2; k++)
                        if (k >= 0 && k < n && cost[y - 1][k] + 1 < best) best = cost[y - 1][k] + 1;
                }
                cost[y][i] = best + apart(p->at + (x - p->first) * p->step, sy, AT(x, y).x, AT(x, y).y);
            }
        int i = 0;
        for (int k = 1; k < n; k++) if (cost[bottom - 1][k] < cost[bottom - 1][i]) i = k;
        for (int y = bottom - 1; y >= top; y--) {
            edge[side][y] = start + i;
            if (y == top) break;
            int to = i;
            for (int k = i - 2; k <= i + 2; k++)
                if (k >= 0 && k < n && cost[y - 1][k] + (k != i) < cost[y - 1][to] + (to != i)) to = k;
            i = to;
        }
    }
    for (int y = top; y < bottom; y++)
        for (int x = edge[0][y]; x <= edge[1][y]; x++) {
            int sy = y - p->down;
            AT(x, y).x = p->at + (x - p->first) * p->step;
            AT(x, y).y = sy < 0 ? 0 : sy >= VIEW_H ? VIEW_H - 1 : sy;
        }
}

static int path_at(int x, int y) { return near_pic[y][x] >= 32 && near_pic[y][x] < 56; }

// Finds the path in a column of the original: the lowest long run of its
// colours, or the highest one (the ledges at both ends).
static void path_in(int x, int ledge, int *top, int *bottom) {
    *top = 150, *bottom = 180;
    for (int y = VIEW_H - 1; y > 110; y--) {
        int n = 0;                                      // a run may have single dark spots in it
        while (y - n > 110 && (path_at(x, y - n) || (n && path_at(x, y - n - 1)))) n++;
        if (n >= 14) {
            *top = y - n + 1, *bottom = y;
            if (!ledge) return;
        }
        y -= n;
    }
}

static int mod(int a, int n) { a %= n; return a < 0 ? a + n : a; }

static int noise(int x, int y) {
    u32 v = x * 374761393u + y * 668265263u;
    v = (v ^ v >> 13) * 1274126177u;
    return (v ^ v >> 16) & 255;
}

// Draws the path and the ground under it in one column. `at` is a column of the
// original whose path is taken, stretched to run from top to bottom. The path
// that is there already shows through as far as `keep` (0 to 256) says.
static void pave(int x, int at, int top, int bottom, int keep) {
    int t, b;
    path_in(at, 0, &t, &b);
    while (near_pic[b][at] < 53) path_in(++at, 0, &t, &b);          // a few columns lack the dark line below the path
    for (int y = top; y < VIEW_H; y++) {
        if (noise(x, y) < keep) continue;
        if (y <= bottom) {
            AT(x, y).x = at;
            AT(x, y).y = t + (y - top) * (b - t) / (bottom - top);
        } else {                                        // the dark ground under the ledge on the left
            AT(x, y).x = mod(x, 29);
            AT(x, y).y = 168 + (y + x / 29 * 7) % 19;
        }
    }
}

static int slope(int a, int b, int i, int n) {          // from a to b, level at both ends
    double t = (double)i / n;
    return (int)(a + (b - a) * t * t * (3 - 2 * t) + 0.5);
}

static void restore(int x, int at, int top) {
    for (int y = top; y < VIEW_H; y++) AT(x, y).x = at, AT(x, y).y = y;
}

void cave_open(void) {
    u8 mask;
    for (int y = 0; y < VIEW_H; y++) {
        for (int x = 0; x < CAVE; x++) menu_pixel(x, y, &near_pic[y][x], &mask);
        for (int x = -SIDE; x < RIGHT; x++) {
            int c = x < CUT ? x : x < CUT + GAP + ON - CUT ? CUT - 1 : x - GAP;
            AT(x, y).x = c < 0 ? 0 : c < CAVE ? c : CAVE - 1;
            AT(x, y).y = y;
        }
    }

    // The stalactites at the ends are cut in half there; the halves of one end
    // are put to those of the other.
    static const Piece ceiling[] = {
        {-19, 6, 613, 1, -10, 0, 0}, {-SIDE, -12, 344, -1, 0, 0, 8},
        {END - 1, END + 35, 7, 1, 10, 0, 0}, {END + 26, RIGHT - 1, 317, 1, 0, 10, 0},
        {334, 369, 42, -1, 0, 11, 0}, {370, 387, 638, -1, -10, 0, 6},
    };
    static const Piece ground[] = {
        {-16, 9, 614, 1, -2, 0, 10}, {-SIDE, -8, 344, -1, 0, 0, 9},
        {END - 10, END + 32, 0, 1, 13, 10, 0}, {END + 23, RIGHT - 1, 312, 1, 4, 10, 0},
        {340, 365, 614, 1, 10, 4, 0}, {356, 388, 0, 1, 20, 10, 8},
    };
    for (int i = 0; i < 6; i++) {
        lay(&ceiling[i], 0, MIDDLE);
        lay(&ground[i], MIDDLE, VIEW_H);
    }

    enum { BLEND = 12 };
    int t, b, t2, b2;
    for (int x = -SIDE; x < BLEND; x++) {               // the ledge on the left
        path_in(x < 0 ? 0 : x, 1, &t, &b);
        if (x >= 0) restore(x, x, t);
        pave(x, 470 + x + SIDE, x < 0 ? slope(t, t - 6, -x, SIDE) : t, x < 0 ? slope(b, b + 3, -x, SIDE) : b, x < 0 ? 0 : 256 * (x + 1) / BLEND);
    }
    for (int x = END - BLEND; x < RIGHT; x++) {            // and on the right
        path_in(x < END ? x - GAP : CAVE - 1, 1, &t, &b);
        if (x < END) restore(x, x - GAP, t);
        pave(x, 380 + x - END + BLEND, x < END ? t : slope(t, t - 5, x - END, SIDE), x < END ? b : slope(b, b + 3, x - END, SIDE), x < END ? 256 * (END - x) / BLEND : 0);
    }
    int first = CUT - BLEND, last = ON + GAP + BLEND;
    path_in(first, 0, &t, &b);
    path_in(last - GAP, 0, &t2, &b2);
    for (int x = first; x <= last; x++) {
        int in = x < CUT ? CUT - x : x >= ON + GAP ? x - ON - GAP + 1 : 0, top = slope(t, t2, x - first, last - first), bottom = slope(b, b2, x - first, last - first);
        if (in) {
            path_in(x < CUT ? x : x - GAP, 0, &top, &bottom);
            restore(x, x < CUT ? x : x - GAP, top);
        }
        pave(x, 120 + x - first, top, bottom, 256 * in / (BLEND + 1));
    }
}

// Where a place in the wide cave comes from in the original.
void cave_from(int at, int y, int *x, int *from_y) {
    *x = from[y][at].x, *from_y = from[y][at].y;
}

/* Made by tools/marks.py from build_backport.h: what to look for in other versions.
 * Do not edit. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../../payload/search.h"

static const char *const rq_names[] = {
    "START",
    "ASKS_MODULE",
    "RENDERER",
    "UPSCALING",
    "ACTIVE",
    "PSSR_TAKES",
    "FSR1_TAKES",
    "PSSR_TAKES_AT",
    "FSR1_TAKES_AT",
    "POOL",
    "BUDGET_AT",
};
static const uint32_t rq_known[] = {
    0xa9c8920,
    0xa9c8950,
    0xfd0c4e0,
    0xfd0c3e0,
    0xfef7460,
    0xaa557d0,
    0xaa3de70,
    0xc4ea190,
    0xc4e9270,
    0xff457d0,
    0x531f5a,
};
/* see qb_mark */
static const qb_mark rq_marks[] = {
    {0, 0x37bffb89, 28, 64, 0, -1, 0, 0xee170ffff87fffff, 0x5c784ffb850eeae5},
    {0, 0xfec5ff89, 57, 63, -64, -1, 0, 0x7fffffffffffc3ff, 0xc2726e72131444ce},
    {0, 0x0850b38d, 23, 60, -127, -1, 0, 0xfffffe1fffc3fff, 0x2167f07374e51548},
    {0, 0xb8a3894c, 5, 64, 21, 0, 0, 0xffc3ffdfee1e1fe1, 0x4212ece23e4a649c},
    {1, 0x000137bf, 3, 64, 21, -1, 0, 0xfff87ffdc2e1ffff, 0xbc2ee7439bcfc044},
    {1, 0xeff9c506, 20, 64, -58, -1, 0, 0xfc3fff87ffffffff, 0x41dbb5f545c53769},
    {1, 0x4c066989, 25, 60, -122, -1, 0, 0xffc3fffffffffff, 0x5e41e748176ac873},
    {2, 0x00acb38b, 22, 64, 17, 0, 0, 0xffffffffffe1c3ff, 0x61f50943d58eb752},
    {2, 0x01f189ae, 27, 64, 22, 0, 0, 0xc3ffff0fc38430f, 0x60f3192318276c7a},
    {2, 0x001310b8, 29, 58, 24, 0, 0, 0x30ffe1ff0fff87f, 0xf32ed9d88d02f348},
    {2, 0xd04effbe, 33, 60, 23, 0, 0, 0xfffc3fff870ff87, 0x53918a9ef57505d5},
    {2, 0x0002e4be, 33, 63, 21, 0, 0, 0x7ffffffffe1c3e1f, 0x850541b0cdedf210},
    {2, 0xbf36c6be, 12, 60, 8, 0, 0, 0xf870861ffc3f0e1, 0x4c1dcffc2df4b61},
    {3, 0x0704868b, 8, 58, 41, 0, 0, 0x3fc21fffe1fffff, 0x308183dfa5382c00},
    {3, 0x2b788008, 46, 61, 26, 0, 0, 0x1e1fffffc387ffff, 0x99b04f15bd0a5e2a},
    {3, 0xbb894478, 6, 64, 22, 0, 0, 0xffe1ffc3fc387fff, 0xd4397841436a1aef},
    {3, 0xa5f8b089, 0, 63, 22, 0, 0, 0x7ffffffe1c3bffff, 0xe5ccf0c7c1610bb9},
    {3, 0x60798b4c, 44, 57, 23, 0, 0, 0x1ff0fff870f87f, 0x83c35d8b15fc111d},
    {3, 0x2c7e8008, 35, 64, 21, 0, 0, 0xfe1f7dfffe1dffff, 0x74ee9428e3c8ab0},
    {4, 0x00066224, 16, 63, 31, 0, 0, 0x7fc3ff870ffe1ff, 0x12dd7af2e8fe66b6},
    {4, 0x00066224, 27, 59, 19, 0, 0, 0x7fffe1ff870f0f, 0xf827a12d75fdfaff},
    {4, 0xb287c6d0, 9, 63, 20, 0, 0, 0x7ffe1f0e1f0fffff, 0x372486414d642f58},
    {4, 0x80410011, 10, 63, 26, 0, 0, 0x3efdfeffc3bfff0f, 0xabe8357809fcc54f},
    {4, 0x216c8310, 14, 61, 23, 0, 0, 0x1ffb87fff87ff43d, 0x6b5290b39ff65764},
    {4, 0x0662be80, 11, 61, 23, 0, 0, 0x1f0ff87ff877ffe1, 0x3d0d68c3aba809d7},
    {5, 0xbb8b44c6, 47, 63, 0, -1, 0, 0x70fffffbc2f0ffff, 0x1da8c99585cdf99f},
    {6, 0x4f8b0850, 31, 63, 0, -1, 0, 0x7fff7ffffefff787, 0x907b573ff14ac1d2},
    {7, 0x8844f631, 15, 61, 10, 0, 24, 0x1ffffff0ffffc3ff, 0xe5823a89895ee0b},
    {7, 0x058d48cc, 11, 63, 15, 0, 24, 0x7e1fffff87f87fe1, 0x9e19cddc6a95e595},
    {8, 0xc766d845, 38, 62, 17, 0, 24, 0x3fffffffffe1c3ff, 0x7abed85420b6bff1},
    {8, 0x7f8b4807, 13, 64, 4, 0, 24, 0xff0bfc2ff0bfff0f, 0xbe7b33cc61501bcd},
    {9, 0xe7814800, 6, 60, 25, 0, 0, 0xe1ffffe1c3ffff, 0x7aeb0e97b4c44f57},
    {9, 0x000123be, 0, 63, 25, 0, 0, 0x7fe1fc30e1c21c3f, 0x7bcd53c15b7d0c81},
    {10, 0xe880758b, 31, 60, 0, -1, 0, 0xfe17f87c387f87f, 0x21ae3832573a61d4},
    {10, 0x4d8d4806, 10, 63, -60, -1, 0, 0x7ff87ffffffffff, 0x7528eb99c299ac08},
    {10, 0x35894cfe, 30, 58, -123, -1, 0, 0x3fe1c3f0e1c387, 0x9fdbaec14088c05b},
};
_Static_assert(11 <= QB_MAX_PLACES && 36 <= QB_MAX_MARKS, "too many");
static const qb_marks rq_to_find = {rq_names, rq_known, 11, rq_marks, 36, 0, 0};

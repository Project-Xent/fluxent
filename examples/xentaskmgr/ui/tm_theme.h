#ifndef TM_THEME_H
#define TM_THEME_H

#include "tm_app.h"

static XtkColor inline tm_heat_color(double ratio, bool dark, bool selected) {
	static uint8_t const k_light [4][3] = {
	  {0xff, 0xf7, 0xe8},
      {0xff, 0xef, 0xd1},
      {0xff, 0xe3, 0xb3},
      {0xff, 0xd1, 0x99}
    };
	static uint8_t const k_dark [4][3] = {
	  {0x0d, 0x25, 0x42},
      {0x13, 0x3b, 0x6e},
      {0x1b, 0x56, 0x9e},
      {0x25, 0x6c, 0xc2}
    };
	static uint8_t const k_alpha [2][4] = {
	  {170, 185, 200, 210},
      {185, 195, 205, 215}
    };
	int            tier = ratio >= 0.65 ? 3 : ratio >= 0.30 ? 2 : ratio >= 0.06 ? 1 : 0;
	uint8_t const *rgb  = dark ? k_dark [tier] : k_light [tier];
	uint8_t        a    = selected ? ( uint8_t ) (k_alpha [dark ? 1 : 0][tier] + 25) : k_alpha [dark ? 1 : 0][tier];
	return xtk_color_rgba(rgb [0], rgb [1], rgb [2], a);
}

static XtkColor inline tm_muted_fg(bool dark) {
	return dark ? xtk_color_rgba(0xa8, 0xb0, 0xbc, 0xff) : xtk_color_rgba(0x5c, 0x64, 0x70, 0xff);
}

static XtkColor inline tm_accent_text(bool dark) {
	return dark ? xtk_color_rgba(0x60, 0xcd, 0xff, 0xff) : xtk_color_rgba(0x00, 0x5f, 0xb8, 0xff);
}

static XentColor inline tm_perf_color(TmPerfKind kind) {
	static uint32_t const k_rgb [5] = {0x2ba8d9, 0x5b8fd8, 0x3aa76d, 0xc84b6a, 0x9a4cb8};
	uint32_t              c         = ( unsigned ) kind < 5u ? k_rgb [kind] : k_rgb [0];
	return xent_color_rgba(( uint8_t ) (c >> 16), ( uint8_t ) (c >> 8), ( uint8_t ) c, 0xff);
}

static XtkColor inline tm_row_sel_bg(bool dark, bool selected) {
	if (!selected) return ( XtkColor ) {0};
	return dark ? xtk_color_rgba(0xff, 0xff, 0xff, 0x16) : xtk_color_rgba(0x00, 0x00, 0x00, 0x0d);
}

#endif

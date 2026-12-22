#ifndef FLUX_ICON_H
#define FLUX_ICON_H

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

char const *flux_icon_fontfamily(void);

typedef struct FluxIconEntry {
	char const    *name;
	wchar_t const *codepoint;
} FluxIconEntry;

static FluxIconEntry const kFluxIconTable [] = {
  {"Accept",            L"\xE8FB"},
  {"Add",               L"\xE710"},
  {"AppIconDefault",    L"\xECAA"},
  {"Back",              L"\xE72B"},
  {"Bold",              L"\xE8DD"},
  {"BulletedList",      L"\xE8FD"},
  {"Camera",            L"\xE722"},
  {"Cancel",            L"\xE711"},
  {"Check",             L"\xE8FB"},
  {"CheckMark",         L"\xE73E"},
  {"CheckboxComposite", L"\xE73A"},
  {"ChevronDown",       L"\xE70D"},
  {"ChevronLeft",       L"\xE76B"},
  {"ChevronRight",      L"\xE76C"},
  {"ChevronUp",         L"\xE70E"},
  {"Close",             L"\xE711"},
  {"Contact",           L"\xE77B"},
  {"Copy",              L"\xE8C8"},
  {"Cut",               L"\xE8C6"},
  {"DateTime",          L"\xEC92"},
  {"Delete",            L"\xE74D"},
  {"Diagnostic",        L"\xE9D9"},
  {"Document",          L"\xE8A5"},
  {"Download",          L"\xE896"},
  {"Edit",              L"\xE70F"},
  {"Emoji",             L"\xE76E"},
  {"Favorite",          L"\xE734"},
  {"Filter",            L"\xE71C"},
  {"Flag",              L"\xE7C1"},
  {"Folder",            L"\xE8B7"},
  {"Font",              L"\xE8D2"},
  {"Forward",           L"\xE72A"},
  {"Gear",              L"\xE713"},
  {"GlobalNavButton",   L"\xE700"},
  {"Globe",             L"\xE774"},
  {"Heart",             L"\xEB51"},
  {"Help",              L"\xE897"},
  {"Hide",              L"\xED1A"},
  {"History",           L"\xE81C"},
  {"Home",              L"\xE80F"},
  {"Import",            L"\xE8B5"},
  {"Info",              L"\xE946"},
  {"Keyboard",          L"\xE765"},
  {"Lightbulb",         L"\xEA80"},
  {"Like",              L"\xEB51"},
  {"Link",              L"\xE71B"},
  {"List",              L"\xEA37"},
  {"Location",          L"\xE81D"},
  {"Lock",              L"\xE72E"},
  {"Mail",              L"\xE715"},
  {"Message",           L"\xE8BD"},
  {"Mic",               L"\xE720"},
  {"Minus",             L"\xE738"},
  {"More",              L"\xE712"},
  {"MoveToFolder",      L"\xE8DE"},
  {"MusicNote",         L"\xEC4F"},
  {"Mute",              L"\xE74F"},
  {"NewFolder",         L"\xE8F4"},
  {"Next",              L"\xE893"},
  {"OpenFile",          L"\xE8E5"},
  {"Paste",             L"\xE77F"},
  {"Pause",             L"\xE769"},
  {"People",            L"\xE716"},
  {"Phone",             L"\xE717"},
  {"Pictures",          L"\xE8B9"},
  {"Pin",               L"\xE718"},
  {"Play",              L"\xE768"},
  {"Plus",              L"\xE710"},
  {"PreviewLink",       L"\xE8A1"},
  {"Previous",          L"\xE892"},
  {"Print",             L"\xE749"},
  {"Puzzle",            L"\xEA86"},
  {"RedEye",            L"\xE7B3"},
  {"Redo",              L"\xE7A6"},
  {"Refresh",           L"\xE72C"},
  {"Rename",            L"\xE8AC"},
  {"Repair",            L"\xE90F"},
  {"Save",              L"\xE74E"},
  {"Search",            L"\xE721"},
  {"Send",              L"\xE724"},
  {"Settings",          L"\xE713"},
  {"Share",             L"\xE72D"},
  {"SlideShow",         L"\xE173"},
  {"Sort",              L"\xE8CB"},
  {"Sound",             L"\xE767"},
  {"Speedometer",       L"\xEC4A"},
  {"Star",              L"\xE734"},
  {"Stop",              L"\xE71A"},
  {"Sync",              L"\xE895"},
  {"TaskView",          L"\xE7C4"},
  {"TiltDown",          L"\xE80A"},
  {"Trash",             L"\xE74D"},
  {"Undo",              L"\xE7A7"},
  {"Unlock",            L"\xE785"},
  {"Upload",            L"\xE898"},
  {"Video",             L"\xE714"},
  {"View",              L"\xE890"},
  {"Volume",            L"\xE767"},
  {"Warning",           L"\xE7BA"},
  {"ZoomIn",            L"\xE8A3"},
  {"ZoomOut",           L"\xE71F"},
};

#define FLUX_ICON_COUNT (sizeof(kFluxIconTable) / sizeof(kFluxIconTable [0]))

static wchar_t const inline *flux_icon_lookup(char const *name) {
	if (!name || !name [0]) return NULL;

	int lo = 0;
	int hi = ( int ) FLUX_ICON_COUNT - 1;

	while (lo <= hi) {
		int mid = lo + (hi - lo) / 2;
		int cmp = strcmp(name, kFluxIconTable [mid].name);
		if (cmp == 0) return kFluxIconTable [mid].codepoint;
		if (cmp < 0) hi = mid - 1;
		else lo = mid + 1;
	}

	return NULL;
}

static bool inline flux_icon_isglyph(char const *utf8) {
	unsigned char const *u = ( unsigned char const * ) utf8;
	if (!u || (u [0] != 0xee && u [0] != 0xef) || !u [1]) return false;
	return u [0] == 0xee || u [1] < 0xa4;
}

#define FLUX_ICON_CHECKMARK  L"\xE73E"
#define FLUX_ICON_CHEVRON_DN L"\xE70D"
#define FLUX_ICON_CLOSE      L"\xE711"
#define FLUX_ICON_SEARCH     L"\xE721"
#define FLUX_ICON_SETTINGS   L"\xE713"
#define FLUX_ICON_ADD        L"\xE710"

static int inline flux_icon_toutf8(wchar_t const *wc, char *out, int cap) {
	if (!wc || !wc [0] || cap < 4) {
		if (out && cap > 0) out [0] = '\0';
		return 0;
	}
	unsigned int cp = ( unsigned int ) wc [0];
	int          n  = 0;
	if (cp < 0x80) { out [n++] = ( char ) cp; }
	else if (cp < 0x800) {
		out [n++] = ( char ) (0xc0 | (cp >> 6));
		out [n++] = ( char ) (0x80 | (cp & 0x3f));
	}
	else {
		out [n++] = ( char ) (0xe0 | (cp >> 12));
		out [n++] = ( char ) (0x80 | ((cp >> 6) & 0x3f));
		out [n++] = ( char ) (0x80 | (cp & 0x3f));
	}
	out [n] = '\0';
	return n;
}

static char const inline *
flux_fonticon_resolveglyph(char const *glyph, char const *font_family, char *buf, size_t cap) {
	if (!glyph || !glyph [0]) return "";
	if (!font_family || !font_family [0]) {
		wchar_t const *wc = flux_icon_lookup(glyph);
		if (wc && flux_icon_toutf8(wc, buf, ( int ) cap) > 0) return buf;
	}
	return glyph;
}

#endif

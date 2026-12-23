#include "app.h"

#define SEG_COUNT 4

static XtkSegmentedItem const kLabeled [SEG_COUNT] = {
  {.text = "All",    .icon = "List"     },
  {.text = "Music",  .icon = "MusicNote"},
  {.text = "Video",  .icon = "Video"    },
  {.text = "Photos", .icon = "Pictures" },
};

static XtkSegmentedItem const kIcons [SEG_COUNT] = {
  {.icon = "List",      .tip = "All"   },
  {.icon = "MusicNote", .tip = "Music" },
  {.icon = "Video",     .tip = "Video" },
  {.icon = "Pictures",  .tip = "Photos"},
};

static XtkSegmentedItem const kPlain [SEG_COUNT] = {
  {.text = "Day"},
  {.text = "Week"},
  {.text = "Month"},
  {.text = "Year", .disabled = true},
};

typedef struct SegmentedDemo {
	char const             *caption;
	XtkSegmentedItem const *items;
	XtkStackDirection       dir;
	XtkSegmentedStyle       style;
} SegmentedDemo;

static SegmentedDemo const kDemos [GALLERY_SEG_COUNT] = {
  [GALLERY_SEG_LABELED]
  = {"Icon and text items; nothing is selected until you pick one.", kLabeled, XTK_STACK_ROW,    XTK_SEGMENTED_DEFAULT},
  [GALLERY_SEG_ICONS] = {"Icon-only items with tooltips.",                               kIcons,   XTK_STACK_ROW,    XTK_SEGMENTED_DEFAULT},
  [GALLERY_SEG_PLAIN] = {"Text-only items; the last one is disabled.",                   kPlain,   XTK_STACK_ROW,    XTK_SEGMENTED_DEFAULT},
  [GALLERY_SEG_VERTICAL]
  = {"A vertical strip stacks the icon above the text.",             kLabeled, XTK_STACK_COLUMN, XTK_SEGMENTED_DEFAULT},
  [GALLERY_SEG_PIVOT]  = {"The Pivot style.",                                             kPlain,   XTK_STACK_ROW,    XTK_SEGMENTED_PIVOT  },
  [GALLERY_SEG_BUTTON] = {"The Button style.",                                            kLabeled, XTK_STACK_ROW,    XTK_SEGMENTED_BUTTON },
};

static char const *segmented_text(GalleryApp *g, int slot) {
	int sel = g->model.segmented_sel [slot];
	if (sel < 0 || sel >= SEG_COUNT) return "Nothing selected yet";
	XtkSegmentedItem const *item = &kDemos [slot].items [sel];
	return gallery_fmt(g, "Selected: %s", item->text ? item->text : item->tip);
}

static char const *segmented_multi_text(GalleryApp *g) {
	return gallery_fmt(
	  g, "Selected: %u", xtk_selranges_count(g->model.segmented_ranges, ( uint32_t ) g->model.segmented_nrange)
	);
}

static void segmented_sync(GalleryApp *g) {
	for (int i = 0; i < GALLERY_SEG_COUNT; i++)
		gallery_settext(g, g->live_output [MSG_SEGMENTED_LABELED + i], segmented_text(g, i));
	gallery_settext(g, g->live_output [MSG_SEGMENTED_RANGES], segmented_multi_text(g));
}

bool page_segmented_build(PageBuild *b) {
	page_sync(b, segmented_sync);
	XtkNodeRef parent = xtk_ref_local(b->content);
	page_header(b, parent, "Segmented", "A compact set of mutually exclusive or combinable options in one strip.");
	for (int i = 0; i < GALLERY_SEG_COUNT; i++) {
		PageDemo   demo = page_demo(b, page_example(b, parent, kDemos [i].caption));
		XtkLocalId seg  = xtk_segmented_create(
		  b->txn, demo.items,
		  &(XtkSegmentedProps) {
			.set   = XTK_SEGMENTED_SEL_MASK | XTK_SEGMENTED_DIR_MASK | XTK_SEGMENTED_STYLE_MASK,
			.sel   = b->app->model.segmented_sel [i],
			.dir   = kDemos [i].dir,
			.style = kDemos [i].style,
		  }
		);
		xtk_txn_setsegitems(b->txn, xtk_ref_local(seg), kDemos [i].items, SEG_COUNT);
		xtk_segmented_onselect(b->txn, xtk_ref_local(seg), page_post, page_bind(b, MSG_SEGMENTED_LABELED + i));
		page_keepout(b, MSG_SEGMENTED_LABELED + i, page_output(b, demo.row, segmented_text(b->app, i)));
	}
	PageDemo   demo = page_demo(b, page_example(b, parent, "Multiple selection."));
	XtkLocalId seg  = xtk_segmented_create(
	  b->txn, demo.items,
	  &(XtkSegmentedProps) {
		.set  = XTK_SEGMENTED_SEL_MASK | XTK_SEGMENTED_MODE_MASK,
		.sel  = -1,
		.mode = XTK_LIST_SELECT_MULTIPLE,
	  }
	);
	xtk_txn_setsegitems(b->txn, xtk_ref_local(seg), kLabeled, SEG_COUNT);
	xtk_txn_setselranges(
	  b->txn, xtk_ref_local(seg), b->app->model.segmented_ranges, ( uint32_t ) b->app->model.segmented_nrange,
	  (XtkChangeStamp) {0}
	);
	xtk_segmented_onselectranges(b->txn, xtk_ref_local(seg), page_post, page_bind(b, MSG_SEGMENTED_RANGES));
	page_keepout(b, MSG_SEGMENTED_RANGES, page_output(b, demo.row, segmented_multi_text(b->app)));
	return true;
}

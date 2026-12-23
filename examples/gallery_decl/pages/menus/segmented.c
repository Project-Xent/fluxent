#include "gallery.h"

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

static XtkEl *segmented_demo(
  XtkUi *ui, Model const *m, char const *caption, XtkSegmentedItem const *items, XtkSegmentedDesc desc, int slot
) {
	int sel           = m->segmented_sel [slot];
	desc.items        = items;
	desc.nitem        = SEG_COUNT;
	desc.sel          = sel;
	desc.select       = xtk_msg(MSG_SEGMENTED_LABELED + slot);
	char const *label = sel >= 0 && sel < SEG_COUNT ? items [sel].text ? items [sel].text : items [sel].tip : NULL;
	return example(
	  ui, caption,
	  demo_card(ui, xtk_segmented(ui, desc), label ? xtk_fmt(ui, "Selected: %s", label) : "Nothing selected yet", NULL)
	);
}

XtkEl *page_segmented(XtkUi *ui, Model const *m) {
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(ui, "Segmented", "A compact set of mutually exclusive or combinable options in one strip."),
		segmented_demo(
		  ui, m, "Icon and text items; nothing is selected until you pick one.", kLabeled, (XtkSegmentedDesc) {0},
		  GALLERY_SEG_LABELED
		),
		segmented_demo(ui, m, "Icon-only items with tooltips.", kIcons, (XtkSegmentedDesc) {0}, GALLERY_SEG_ICONS),
		segmented_demo(
		  ui, m, "Text-only items; the last one is disabled.", kPlain, (XtkSegmentedDesc) {0}, GALLERY_SEG_PLAIN
		),
		segmented_demo(
		  ui, m, "A vertical strip stacks the icon above the text.", kLabeled, (XtkSegmentedDesc) {.vertical = true},
		  GALLERY_SEG_VERTICAL
		),
		segmented_demo(
		  ui, m, "The Pivot style.", kPlain, (XtkSegmentedDesc) {.style = XTK_SEGMENTED_PIVOT}, GALLERY_SEG_PIVOT
		),
		segmented_demo(
		  ui, m, "The Button style.", kLabeled, (XtkSegmentedDesc) {.style = XTK_SEGMENTED_BUTTON}, GALLERY_SEG_BUTTON
		),
		example(
		  ui, "Multiple selection.",
		  demo_card(
			ui,
			xtk_segmented(
			  ui,
			  (XtkSegmentedDesc) {
				.items         = kLabeled,
				.nitem         = SEG_COUNT,
				.sel           = -1,
				.sel_mode      = XTK_LIST_SELECT_MULTIPLE,
				.sel_ranges    = m->segmented_nrange > 0 ? m->segmented_ranges : NULL,
				.nsel_range    = m->segmented_nrange,
				.select_ranges = xtk_msg(MSG_SEGMENTED_RANGES),
			  }
			),
			xtk_fmt(ui, "Selected: %u", xtk_selranges_count(m->segmented_ranges, ( uint32_t ) m->segmented_nrange)),
			NULL
		  )
		)
	  )
	);
}

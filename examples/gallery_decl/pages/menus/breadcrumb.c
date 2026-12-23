#include "gallery.h"

#define FOLDER_COUNT 150

static char const *const kCrumbs [] = {"Home", "Documents", "Projects", "FluXent"};

static char const       *crumb_text(XtkUi *ui, char const *const *items, int click) {
	return click >= 0 ? xtk_fmt(ui, "Clicked: %s", items [click]) : "Click a crumb to navigate.";
}

static XtkEl *breadcrumb_overflow_example(XtkUi *ui, Model const *m) {
	char const *folders [FOLDER_COUNT];
	for (int i = 0; i < FOLDER_COUNT; i++) folders [i] = xtk_fmt(ui, "Folder %d", i + 1);
	XtkEl *bar = xtk_breadcrumb(
	  ui, (XtkBreadcrumbDesc) {.items = folders, .nitem = FOLDER_COUNT, .click = xtk_msg(MSG_BREADCRUMB_DEEP)}
	);
	return example(
	  ui, "A path with 150 segments. Open the ellipsis to scroll through the hidden folders.",
	  demo_card(ui, xtk_sized(bar, 300.0f, NAN), crumb_text(ui, folders, m->breadcrumb_deep), NULL)
	);
}

XtkEl *page_breadcrumb(XtkUi *ui, Model const *m) {
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(ui, "BreadcrumbBar", "Shows the path to the current location. Every crumb posts ItemClicked."),
		example(
		  ui, "A four-segment breadcrumb.",
		  demo_card(
			ui,
			xtk_breadcrumb(ui, (XtkBreadcrumbDesc) {.items = kCrumbs, .nitem = 4, .click = xtk_msg(MSG_BREADCRUMB)}),
			crumb_text(ui, kCrumbs, m->breadcrumb_click), NULL
		  )
		),
		breadcrumb_overflow_example(ui, m)
	  )
	);
}

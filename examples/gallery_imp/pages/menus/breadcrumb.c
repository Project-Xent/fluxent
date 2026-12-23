#include "app.h"

#include <math.h>
#include <stdio.h>

#define FOLDER_COUNT 150

static char const *const kCrumbs [] = {"Home", "Documents", "Projects", "FluXent"};

static char const       *crumb_text(GalleryApp *g) {
	int click = g->model.breadcrumb_click;
	return click >= 0 ? gallery_fmt(g, "Clicked: %s", kCrumbs [click]) : "Click a crumb to navigate.";
}

static char const *folder_text(GalleryApp *g) {
	int click = g->model.breadcrumb_deep;
	return click >= 0 ? gallery_fmt(g, "Clicked: Folder %d", click + 1) : "Click a crumb to navigate.";
}

static void breadcrumb_sync(GalleryApp *g) {
	gallery_settext(g, g->live_output [MSG_BREADCRUMB], crumb_text(g));
	gallery_settext(g, g->live_output [MSG_BREADCRUMB_DEEP], folder_text(g));
}

static XtkLocalId breadcrumb(PageBuild *b, XtkNodeRef parent, char const *const *items, int count, int tag) {
	XtkLocalId crumb
	  = xtk_breadcrumb_create(b->txn, parent, &(XtkSelectionProps) {.set = XTK_SELECTION_NITEM_MASK, .nitem = count});
	xtk_txn_setitems(b->txn, xtk_ref_local(crumb), items, count);
	xtk_breadcrumb_onselect(b->txn, xtk_ref_local(crumb), page_post, page_bind(b, tag));
	return crumb;
}

bool page_breadcrumb_build(PageBuild *b) {
	page_sync(b, breadcrumb_sync);
	XtkNodeRef parent = xtk_ref_local(b->content);
	page_header(b, parent, "BreadcrumbBar", "Shows the path to the current location. Every crumb posts ItemClicked.");
	PageDemo demo = page_demo(b, page_example(b, parent, "A four-segment breadcrumb."));
	breadcrumb(b, demo.items, kCrumbs, 4, MSG_BREADCRUMB);
	page_keepout(b, MSG_BREADCRUMB, page_output(b, demo.row, crumb_text(b->app)));
	char        names [FOLDER_COUNT][16];
	char const *folders [FOLDER_COUNT];
	for (int i = 0; i < FOLDER_COUNT; i++) {
		snprintf(names [i], sizeof(names [i]), "Folder %d", i + 1);
		folders [i] = names [i];
	}
	PageDemo deep = page_demo(
	  b, page_example(b, parent, "A path with 150 segments. Open the ellipsis to scroll through the hidden folders.")
	);
	ui_size(b->txn, breadcrumb(b, deep.items, folders, FOLDER_COUNT, MSG_BREADCRUMB_DEEP), 300.0f, NAN);
	page_keepout(b, MSG_BREADCRUMB_DEEP, page_output(b, deep.row, folder_text(b->app)));
	return true;
}

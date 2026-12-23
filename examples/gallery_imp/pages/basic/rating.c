#include "app.h"

static void        page_rating_sync(GalleryApp *g);

static char const *rating_text(GalleryApp *g, double value) {
	return value >= 0.0 ? gallery_fmt(g, "Value: %.0f", value) : "Unset (-1). Click a star to rate.";
}

bool page_rating_build(PageBuild *b) {
	page_sync(b, page_rating_sync);
	Model const *m      = &b->app->model;
	XtkNodeRef   parent = xtk_ref_local(b->content);

	page_header(
	  b, parent, "RatingControl",
	  "A star strip: hovering previews the prospective rating under the pointer, a click commits, "
	  "and re-clicking the current rating clears it back to unset (-1)."
	);
	{
		XtkNodeRef ex     = page_example(b, parent, "An interactive RatingControl with a caption.");
		PageDemo   demo   = page_demo(b, ex);
		XtkLocalId rating = xtk_rating_create(
		  b->txn, demo.items,
		  &(XtkRatingProps) {
			.set   = XTK_RATING_VALUE_MASK
		           | XTK_RATING_MAX_MASK
		           | XTK_RATING_TEXT_MASK
		           | XTK_RATING_CLEAR_MASK
		           | XTK_RATING_READONLY_MASK,
			.value = m->rating_value,
			.max   = 5.0,
			.text  = "Your rating",
			.clear = true,
		  }
		);
		xtk_rating_onrating(b->txn, xtk_ref_local(rating), page_post, page_bind(b, MSG_RATING));
		XtkLocalId output = page_output(b, demo.row, rating_text(b->app, m->rating_value));
		page_keepout(b, MSG_RATING, output);
	}
	{
		XtkNodeRef ex   = page_example(b, parent, "Read-only, displaying a fractional average as a partial fill.");
		PageDemo   demo = page_demo(b, ex);
		xtk_rating_create(
		  b->txn, demo.items,
		  &(XtkRatingProps) {
			.set      = XTK_RATING_VALUE_MASK | XTK_RATING_MAX_MASK | XTK_RATING_TEXT_MASK | XTK_RATING_READONLY_MASK,
			.value    = 3.5,
			.max      = 5.0,
			.text     = "154 ratings",
			.readonly = true,
		  }
		);
		page_output(b, demo.row, "Value: 3.5");
	}
	{
		XtkNodeRef ex     = page_example(b, parent, "Custom ItemInfo glyphs.");
		PageDemo   demo   = page_demo(b, ex);
		XtkLocalId rating = xtk_rating_create(
		  b->txn, demo.items,
		  &(XtkRatingProps) {
			.set        = XTK_RATING_VALUE_MASK
		                | XTK_RATING_MAX_MASK
		                | XTK_RATING_CLEAR_MASK
		                | XTK_RATING_GLYPH_MASK
		                | XTK_RATING_UNSETGLYPH_MASK,
			.value      = m->rating_glyph,
			.max        = 5.0,
			.clear      = true,
			.glyph      = "\xEE\xAD\x92",
			.unsetglyph = "\xEE\xAD\x91",
		  }
		);
		xtk_rating_onrating(b->txn, xtk_ref_local(rating), page_post, page_bind(b, MSG_RATING_GLYPH));
		page_keepout(b, MSG_RATING_GLYPH, page_output(b, demo.row, rating_text(b->app, m->rating_glyph)));
	}
	return true;
}

static void page_rating_sync(GalleryApp *g) {
	gallery_settext(g, g->live_output [MSG_RATING], rating_text(g, g->model.rating_value));
	gallery_settext(g, g->live_output [MSG_RATING_GLYPH], rating_text(g, g->model.rating_glyph));
}

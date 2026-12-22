#include "app.h"

static char const *tooltip_evts_text(GalleryApp *g) {
	return gallery_fmt(g, "Opened/Closed events: %d", g->model.tooltip_evts);
}

static void tooltip_sync(GalleryApp *g) { gallery_settext(g, g->live_output [MSG_TOOLTIP_EVT], tooltip_evts_text(g)); }

bool        page_tooltip_build(PageBuild *b) {
	page_sync(b, tooltip_sync);
	XtkNodeRef parent = xtk_ref_local(b->content);
	page_header(
	  b, parent, "ToolTip", "Attach a tooltip to any element with xtk_tooltip; it shows after a short hover."
	);
	XtkNodeRef ex   = page_example(b, parent, "A Button with a ToolTip.");
	XtkLocalId card = xtk_card_create(
	  b->txn, ex,
	  &(XtkContainerProps) {
		.set   = XTK_CONTAINER_DIR_MASK
	           | XTK_CONTAINER_ITEMS_MASK
	           | XTK_CONTAINER_PL_MASK
	           | XTK_CONTAINER_PT_MASK
	           | XTK_CONTAINER_PR_MASK
	           | XTK_CONTAINER_PB_MASK,
		.dir   = XTK_STACK_COLUMN,
		.items = XENT_FLEX_ALIGN_STRETCH,
		.pl    = 16.0f,
		.pt    = 16.0f,
		.pr    = 16.0f,
		.pb    = 16.0f,
	  }
	);
	XtkLocalId row = xtk_container_create(
	  b->txn, xtk_ref_local(card),
	  &(XtkContainerProps) {
		.set   = XTK_CONTAINER_DIR_MASK
	           | XTK_CONTAINER_ITEMS_MASK
	           | XTK_CONTAINER_GAP_MASK
	           | XTK_CONTAINER_FILL_MASK
	           | XTK_CONTAINER_WRAP_MASK,
		.dir   = XTK_STACK_ROW,
		.items = XENT_FLEX_ALIGN_CENTER,
		.gap   = 8.0f,
		.fill  = true,
		.wrap  = XENT_FLEX_WRAP,
	  }
	);
	xtk_button_create(
	  b->txn, xtk_ref_local(row),
	  &(XtkButtonProps) {
		.set     = XTK_BUTTON_TEXT_MASK | XTK_BUTTON_TIP_MASK | XTK_BUTTON_ENABLED_MASK,
		.text    = "Hover me",
		.tip     = "A simple ToolTip on a Button",
		.enabled = true,
	  }
	);
	xtk_button_create(
	  b->txn, xtk_ref_local(row),
	  &(XtkButtonProps) {
		.set       = XTK_BUTTON_ICON_MASK | XTK_BUTTON_TIP_MASK | XTK_BUTTON_ENABLED_MASK | XTK_BUTTON_ANAME_MASK,
		.icon      = "Save",
		.tip       = "Icon-only buttons especially need one",
		.enabled   = true,
		.aname     = "Save",
		.aname_len = 4,
	  }
	);
	{
		PageDemo demo = page_demo(
		  b,
		  page_example(b, parent, "ToolTip with custom Placement, Offset, PlacementTarget, and Opened/Closed events.")
		);
		XtkLocalId btn = ui_button(b->txn, demo.items, "Hover (points to target)", NULL, XTK_BUTTON_STANDARD);
		XtkLocalId tip = xtk_tooltip_create(
		  b->txn, xtk_ref_local(btn),
		  &(XtkOverlayProps) {
			.set       = XTK_OVERLAY_TEXT_MASK
		               | XTK_OVERLAY_PLACEMENT_MASK
		               | XTK_OVERLAY_OFFSETX_MASK
		               | XTK_OVERLAY_OFFSETY_MASK
		               | XTK_OVERLAY_TARGETID_MASK,
			.text      = "Below the pointer, or below [Anchor] on keyboard focus",
			.placement = XTK_FLYOUT_PLACE_BOTTOM,
			.offsetx   = 12.0f,
			.offsety   = 6.0f,
			.targetid  = "tip-anchor",
		  }
		);
		xtk_tooltip_onopened(b->txn, xtk_ref_local(tip), page_post, page_bind(b, MSG_TOOLTIP_EVT));
		xtk_tooltip_onclosed(b->txn, xtk_ref_local(tip), page_post, page_bind(b, MSG_TOOLTIP_EVT));
		xtk_text_create(
		  b->txn, demo.items,
		  &(XtkTextProps) {
			.set        = XTK_TEXT_TEXT_MASK | XTK_TEXT_FONTWEIGHT_MASK | XTK_TEXT_AID_MASK,
			.text       = "[Anchor]",
			.fontweight = FLUX_FONT_SEMI_BOLD,
			.aid        = "tip-anchor",
			.aid_len    = 10,
		  }
		);
		page_keepout(b, MSG_TOOLTIP_EVT, page_output(b, demo.row, tooltip_evts_text(b->app)));
	}
	return true;
}

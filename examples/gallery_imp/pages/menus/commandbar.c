#include "app.h"

static char const *const kShareTargets [3] = {"Email", "Copy link", "Nearby share"};

static char const       *bar_status(GalleryApp *g) {
	Model const *m   = &g->model;
	char const  *cmd = m->cb_last >= 0 ? kCbCommands [m->cb_last] : "none";
	char const  *fly
	  = m->cb_flyout_choice >= 0 && m->cb_flyout_choice < 3 ? kShareTargets [m->cb_flyout_choice] : "none";
	char const *flt = m->cb_filter && m->cb_filter [0] ? m->cb_filter : "empty";
	char const *ovf = m->cb_ovf_action == XTK_OVERFLOW_ADDING   ? "AddingToOverflow"
	                : m->cb_ovf_action == XTK_OVERFLOW_REMOVING ? "RemovingFromOverflow"
	                                                            : "none";
	return gallery_fmt(
	  g, "Cmd: %s | Share flyout: %s | Filter: %s | Stage: %s (%d) | DynamicOverflow: %s (%d)", cmd, fly, flt,
	  m->cb_stage ? m->cb_stage : "Closed", m->cb_evts, ovf, m->cb_ovf_count
	);
}

static void       commandbar_sync(GalleryApp *g) { gallery_settext(g, g->live_output [MSG_CB_ACTION], bar_status(g)); }

static XtkLocalId command(PageBuild *b, XtkNodeRef bar, int i, bool secondary, char const *accel) {
	uint64_t   set   = XTK_APPBARBUTTON_TEXT_MASK | XTK_APPBARBUTTON_ICON_MASK | XTK_APPBARBUTTON_SECONDARY_MASK;
	XtkLocalId local = xtk_appbarbutton_create(
	  b->txn, bar,
	  &(XtkAppBarButtonProps) {
		.set       = set | (accel ? XTK_APPBARBUTTON_ACCEL_MASK : 0u),
		.text      = kCbCommands [i],
		.icon      = kCbCommands [i],
		.accel     = accel,
		.secondary = secondary,
	  }
	);
	xtk_appbarbutton_oninvoke(b->txn, xtk_ref_local(local), page_post, page_bind_i(b, MSG_CB_ACTION, i));
	return local;
}

static void share_flyout(PageBuild *b, XtkNodeRef bar) {
	static char const *const kIcons [3] = {"Mail", "Link", "Share"};
	XtkNodeRef               btn        = xtk_ref_local(command(b, bar, 2, false, NULL));
	XtkNodeRef               fly        = xtk_ref_local(xtk_menufly_create(b->txn, btn, &(XtkOverlayProps) {0}));
	for (int i = 0; i < 3; i++) {
		XtkLocalId item = xtk_menuitem_create(
		  b->txn, fly,
		  &(XtkItemProps) {
			.set  = XTK_ITEM_TEXT_MASK | XTK_ITEM_ICON_MASK,
			.text = kShareTargets [i],
			.icon = kIcons [i],
		  }
		);
		xtk_menuitem_oninvoke(b->txn, xtk_ref_local(item), page_post, page_bind_i(b, MSG_CB_FLYOUT_ITEM, i));
	}
}

static void filter_element(PageBuild *b, XtkNodeRef bar) {
	XtkLocalId el = xtk_appbarelement_create(
	  b->txn, bar,
	  &(XtkAppBarElementProps) {
		.set = XTK_APPBARELEMENT_PL_MASK | XTK_APPBARELEMENT_PT_MASK | XTK_APPBARELEMENT_PR_MASK,
		.pl  = 4.0f,
		.pt  = 8.0f,
		.pr  = 4.0f,
	  }
	);
	XtkLocalId tb = xtk_textbox_create(
	  b->txn, xtk_ref_local(el),
	  &(XtkTextBoxProps) {
		.set         = XTK_TEXTBOX_W_MASK | XTK_TEXTBOX_PLACEHOLDER_MASK,
		.w           = 136.0f,
		.placeholder = "Quick filter...",
	  }
	);
	xtk_textbox_onchange(b->txn, xtk_ref_local(tb), page_post, page_bind(b, MSG_CB_FILTER));
}

static void toggle(PageBuild *b, XtkNodeRef bar, char const *text, char const *icon, bool secondary, int tag) {
	XtkLocalId local = xtk_appbartoggle_create(
	  b->txn, bar,
	  &(XtkAppBarToggleProps) {
		.set       = XTK_APPBARTOGGLE_TEXT_MASK | XTK_APPBARTOGGLE_ICON_MASK | XTK_APPBARTOGGLE_SECONDARY_MASK,
		.text      = text,
		.icon      = icon,
		.secondary = secondary,
	  }
	);
	xtk_appbartoggle_onchange(b->txn, xtk_ref_local(local), page_post, page_bind(b, tag));
}

static void separator(PageBuild *b, XtkNodeRef bar) {
	( void ) xtk_appbarsep_create(b->txn, bar, &(XtkAppBarSeparatorProps) {0});
}

static XtkNodeRef bar_card(PageBuild *b, XtkNodeRef parent, char const *caption, XtkCommandBarProps const *props) {
	XtkNodeRef card
	  = xtk_ref_local(ui_card(b->txn, page_example(b, parent, caption), 12.0f, XENT_FLEX_ALIGN_STRETCH, 16.0f));
	XtkLocalId bar = xtk_commandbar_create(b->txn, card, props);
	XtkNodeRef ref = xtk_ref_local(bar);
	xtk_commandbar_onopen(b->txn, ref, page_post, page_bind(b, MSG_CB_OPEN));
	xtk_commandbar_onopening(b->txn, ref, page_post, page_bind(b, MSG_CB_OPENING));
	xtk_commandbar_onopened(b->txn, ref, page_post, page_bind(b, MSG_CB_OPENED));
	xtk_commandbar_onclosing(b->txn, ref, page_post, page_bind(b, MSG_CB_CLOSING));
	xtk_commandbar_onclosed(b->txn, ref, page_post, page_bind(b, MSG_CB_CLOSED));
	xtk_commandbar_onoverflowchanging(b->txn, ref, page_post, page_bind(b, MSG_CB_OVERFLOW));
	return ref;
}

bool page_commandbar_build(PageBuild *b) {
	page_sync(b, commandbar_sync);
	XtkNodeRef parent = xtk_ref_local(b->content);
	page_header(
	  b, parent, "CommandBar", "A toolbar for primary commands, with secondary commands in an overflow menu."
	);
	XtkNodeRef bar = bar_card(
	  b, parent, "Custom left Content, AppBarElementContainer (TextBox), AppBarButton.Flyout (Share), Opening/Closing.",
	  &(XtkCommandBarProps) {0}
	);
	XtkLocalId left = ui_text(b->txn, bar, "Now editing: roadmap.docx", 13.0f, FLUX_FONT_SEMI_BOLD);
	xtk_txn_set(
	  b->txn, xtk_ref_local(left), XTK_PROP_MARGIN_LEFT, (XtkValue) {.kind = XTK_VALUE_F32, .u.f32 = 8.0f},
	  (XtkChangeStamp) {0}
	);
	filter_element(b, bar);
	command(b, bar, 0, false, NULL);
	command(b, bar, 1, false, NULL);
	share_flyout(b, bar);
	separator(b, bar);
	toggle(b, bar, "Favorite", "Favorite", false, MSG_CB_FAV);
	command(b, bar, 8, true, "Ctrl+I");
	command(b, bar, 9, true, "Ctrl+P");
	bar = bar_card(
	  b, parent, "Labels on the right with dynamic overflow and DynamicOverflowItemsChanging.",
	  &(XtkCommandBarProps) {
		.set     = XTK_COMMANDBAR_LABELS_MASK | XTK_COMMANDBAR_DYNAMIC_MASK,
		.labels  = XTK_LABEL_RIGHT,
		.dynamic = true,
	  }
	);
	( void ) ui_text(b->txn, bar, "Toolbar", 13.0f, FLUX_FONT_REGULAR);
	for (int i = 0; i < 4; i++) command(b, bar, i, false, NULL);
	separator(b, bar);
	for (int i = 4; i < 8; i++) command(b, bar, i, false, NULL);
	toggle(b, bar, "Bold", "Font", true, MSG_CB_BOLD);
	command(b, bar, 8, true, "Ctrl+I");
	bar = bar_card(
	  b, parent, "Minimal closed display mode.",
	  &(XtkCommandBarProps) {.set = XTK_COMMANDBAR_MODE_MASK, .mode = XTK_APPBAR_MINIMAL}
	);
	command(b, bar, 0, false, NULL);
	command(b, bar, 1, false, NULL);
	command(b, bar, 9, true, "Ctrl+P");
	page_keepout(b, MSG_CB_ACTION, page_note(b, parent, bar_status(b->app)));
	return true;
}

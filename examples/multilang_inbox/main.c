#include "inbox.h"

#include <fluxent/flux_app.h>
#include <fluxent/flux_theme.h>
#include <fluxent/fluxent.h>

#include <math.h>
#include <stdio.h>
#include <windows.h>

static void set_status(InboxState *s, char const *msg) {
	snprintf(s->status, sizeof(s->status), "%s", msg);
	s->status_open = true;
}

static void apply_filter(InboxState *s, int filter) {
	s->filter = filter;
	if (!inbox_matches_filter(filter, &kInboxThreads [s->selected])) s->selected = inbox_first_visible(filter);
	s->rtl_workspace = kInboxThreads [s->selected].rtl;
}

static void handle_send(InboxState *s) {
	InboxThread const *t = &kInboxThreads [s->selected];
	char               buf [160];
	snprintf(buf, sizeof(buf), "Dispatched %s reply to %s.", t->lang, t->sender);
	set_status(s, buf);
}

static void handle_reply_menu(InboxState *s, int idx) {
	static char const *const kActions [] = {"Reply All", "Forward", "Mark Reviewed"};
	char const              *act         = (idx >= 0 && idx < 3) ? kActions [idx] : "Action";
	char                     buf [160];
	snprintf(buf, sizeof(buf), "%s triggered for %s.", act, kInboxThreads [s->selected].lang);
	set_status(s, buf);
}

static void handle_dialog(InboxState *s, int result) {
	s->dialog_open = false;
	if (result == 1) handle_send(s);
	else set_status(s, "Dispatch cancelled; focus restored to Dispatch.");
}

typedef void (*InboxMsgFn)(InboxState *s, XtkMsg msg);

static void  msg_filter(InboxState *s, XtkMsg msg) { apply_filter(s, msg.i); }

static void  msg_select_thread(InboxState *s, XtkMsg msg) {
	if (msg.i < 0 || msg.i >= kInboxThreadCount) return;
	s->selected      = msg.i;
	s->rtl_workspace = kInboxThreads [s->selected].rtl;
}

static void msg_toggle_rtl(InboxState *s, XtkMsg msg) { s->rtl_workspace = msg.b; }

static void msg_toggle_theme(InboxState *s, XtkMsg msg) {
	s->dark_theme = msg.b;
	flux_theme_setmode(flux_app_theme(s->app), s->dark_theme ? FLUX_THEME_DARK : FLUX_THEME_LIGHT);
	flux_window_setdark(flux_app_window(s->app), s->dark_theme);
}

static void msg_reply_primary(InboxState *s, XtkMsg msg) {
	( void ) msg;
	handle_send(s);
}

static void msg_reply_menu(InboxState *s, XtkMsg msg) { handle_reply_menu(s, msg.i); }

static void msg_edit_reply(InboxState *s, XtkMsg msg) { inbox_set_reply(s, s->selected, ( char const * ) msg.ptr); }

static void msg_send_reply(InboxState *s, XtkMsg msg) {
	( void ) msg;
	handle_send(s);
}

static void msg_open_dispatch(InboxState *s, XtkMsg msg) {
	( void ) msg;
	s->dialog_open = true;
}

static void msg_dialog_result(InboxState *s, XtkMsg msg) { handle_dialog(s, msg.i); }

static void msg_toggle_guide(InboxState *s, XtkMsg msg) {
	( void ) msg;
	s->tip_open = !s->tip_open;
}

static void msg_tip_action(InboxState *s, XtkMsg msg) {
	( void ) msg;
	s->tip_open = false;
	set_status(s, "Keyboard shortcuts: Tab, Alt+R, Alt+D, Alt+K, Ctrl+Arrow word jump.");
}

static void msg_tip_close(InboxState *s, XtkMsg msg) {
	( void ) msg;
	s->tip_open = false;
}

static void msg_status_close(InboxState *s, XtkMsg msg) {
	( void ) msg;
	s->status_open = false;
}

static InboxMsgFn const k_msg_fn [] = {
  [MSG_FILTER]           = msg_filter,
  [MSG_SELECT_THREAD]    = msg_select_thread,
  [MSG_TOGGLE_RTL_SHELL] = msg_toggle_rtl,
  [MSG_TOGGLE_THEME]     = msg_toggle_theme,
  [MSG_REPLY_PRIMARY]    = msg_reply_primary,
  [MSG_REPLY_MENU]       = msg_reply_menu,
  [MSG_EDIT_REPLY]       = msg_edit_reply,
  [MSG_SEND_REPLY]       = msg_send_reply,
  [MSG_OPEN_DISPATCH]    = msg_open_dispatch,
  [MSG_DIALOG_RESULT]    = msg_dialog_result,
  [MSG_TOGGLE_GUIDE]     = msg_toggle_guide,
  [MSG_TIP_ACTION]       = msg_tip_action,
  [MSG_TIP_CLOSE]        = msg_tip_close,
  [MSG_STATUS_CLOSE]     = msg_status_close,
};

static void inbox_update(void *model, XtkMsg msg) {
	if (( unsigned ) msg.tag >= sizeof(k_msg_fn) / sizeof(k_msg_fn [0])) return;
	InboxMsgFn fn = k_msg_fn [msg.tag];
	if (fn) fn(( InboxState * ) model, msg);
}

static XtkEl *toolbar_view(XtkUi *ui, InboxState const *s) {
	static XtkSelectorItem const kFilters [] = {
	  {.text = "All (14)",          .icon = "Mail" },
	  {.text = "RTL Languages (8)", .icon = "Globe"},
	  {.text = "LTR Languages (6)", .icon = "Font" },
	};
	XtkMenuItemDesc const kMenu [] = {
	  {.label = "Reply All", .icon = "People", .click = xtk_msg_i(MSG_REPLY_MENU, 0)},
	  {.label = "Forward", .icon = "Forward", .click = xtk_msg_i(MSG_REPLY_MENU, 1)},
	  {.label = NULL, .icon = NULL, .click = {0}},
	  {.label = "Mark Reviewed", .icon = "CheckMark", .click = xtk_msg_i(MSG_REPLY_MENU, 2)},
	};
	XtkEl *filter_bar = xtk_automation(
	  ui,
	  xtk_selector(
		ui, (XtkSelectorBarDesc) {.items = kFilters, .nitem = 3, .sel = s->filter, .select = xtk_msg(MSG_FILTER)}
	  ),
	  &(XtkAutomation) {.id = "filter-bar", .name = "Script filter"}
	);
	XtkEl *reply_btn = xtk_automation(
	  ui,
	  xtk_split(
		ui, "Reply", (XtkSplitDesc) {.icon = "Message", .click = xtk_msg(MSG_REPLY_PRIMARY), .items = kMenu, .nitem = 4}
	  ),
	  &(XtkAutomation) {.id = "btn-reply", .name = "Reply", .access_key = "R"}
	);
	XtkEl *dispatch_btn = xtk_automation(
	  ui,
	  xtk_button(
		ui, "Dispatch\xE2\x80\xA6\xE2\x80\x8E", (XtkButtonDesc) {.icon = "Send", .click = xtk_msg(MSG_OPEN_DISPATCH)}
	  ),
	  &(XtkAutomation) {.id = "btn-dispatch", .name = "Dispatch", .access_key = "D"}
	);
	XtkEl *guide_btn = xtk_automation(
	  ui,
	  xtk_button(
		ui, s->tip_open ? "Hide Guide" : "Keyboard Guide",
		(XtkButtonDesc) {.icon = "Keyboard", .click = xtk_msg(MSG_TOGGLE_GUIDE)}
	  ),
	  &(XtkAutomation) {.id = "btn-guide", .name = "Keyboard Guide", .access_key = "K"}
	);
	XtkEl *rtl_sw = xtk_row(
	  ui, (XtkStackDesc) {.gap = 6, .align = XENT_FLEX_ALIGN_CENTER},
	  xtk_kids(
		xtk_text(ui, "RTL Shell", (XtkTextDesc) {.size = 12}),
		xtk_automation(
		  ui, xtk_switch(ui, (XtkToggleDesc) {.checked = s->rtl_workspace, .change = xtk_msg(MSG_TOGGLE_RTL_SHELL)}),
		  &(XtkAutomation) {.id = "sw-rtl", .name = "RTL Shell"}
		)
	  )
	);
	XtkEl *theme_sw = xtk_row(
	  ui, (XtkStackDesc) {.gap = 6, .align = XENT_FLEX_ALIGN_CENTER},
	  xtk_kids(
		xtk_text(ui, "Dark", (XtkTextDesc) {.size = 12}),
		xtk_automation(
		  ui, xtk_switch(ui, (XtkToggleDesc) {.checked = s->dark_theme, .change = xtk_msg(MSG_TOGGLE_THEME)}),
		  &(XtkAutomation) {.id = "sw-theme", .name = "Dark Theme"}
		)
	  )
	);
	return xtk_automation(
	  ui,
	  xtk_row(
		ui, (XtkStackDesc) {.gap = 10, .align = XENT_FLEX_ALIGN_CENTER, .wrap = XENT_FLEX_WRAP},
		xtk_kids(filter_bar, xtk_spacer(ui), reply_btn, dispatch_btn, guide_btn, rtl_sw, theme_sw)
	  ),
	  &(XtkAutomation) {.id = "command-bar", .name = "Inbox Actions", .landmark = XTK_LANDMARK_NAVIGATION}
	);
}

static XtkEl *thread_row_card(XtkUi *ui, int idx, int pos, int total, bool selected) {
	InboxThread const *t = &kInboxThreads [idx];
	XtkButtonDesc      b = {
	  .style = selected ? XTK_BUTTON_ACCENT : XTK_BUTTON_STANDARD,
	  .click = xtk_msg_i(MSG_SELECT_THREAD, idx),
	};
	XtkEl *btn = xtk_sized(
	  xtk_lang(
		ui,
		xtk_automation(
		  ui, xtk_button(ui, xtk_fmt(ui, "%s — %s", t->lang, t->subject), b),
		  &(XtkAutomation) {
			.id       = xtk_fmt(ui, "thread-%s", t->lang),
			.name     = xtk_fmt(ui, "%s, %s, %s", t->sender, t->lang, t->subject),
			.position = pos,
			.size     = total,
		  }
		),
		t->lang
	  ),
	  372.0f, NAN
	);
	return xtk_keyed(ui, t->lang, btn);
}

static int count_group(int filter, bool want_rtl) {
	int n = 0;
	for (int i = 0; i < kInboxThreadCount; i++) {
		InboxThread const *t = &kInboxThreads [i];
		if (t->rtl == want_rtl && inbox_matches_filter(filter, t)) n++;
	}
	return n;
}

static XtkEl *group_label(XtkUi *ui, char const *key, char const *title) {
	return xtk_keyed(
	  ui, key,
	  xtk_margin(
		xtk_text(ui, title, (XtkTextDesc) {.size = 12, .weight = XTK_FONT_SEMI_BOLD}),
		(XentInsets) {.left = 4.0f, .top = 4.0f, .right = 4.0f, .bottom = 2.0f}
	  )
	);
}

static int append_group(
  XtkUi *ui, InboxState const *s, bool want_rtl, int grp_n, char const *key, char const *title, XtkEl **items, int out,
  int *pos, int total
) {
	if (grp_n == 0) return out;
	if (out > 0) items [out++] = xtk_keyed(ui, "grp-divider", xtk_divider(ui));
	items [out++] = group_label(ui, key, title);
	for (int i = 0; i < kInboxThreadCount; i++) {
		InboxThread const *t = &kInboxThreads [i];
		if (t->rtl != want_rtl || !inbox_matches_filter(s->filter, t)) continue;
		items [out++] = thread_row_card(ui, i, ++(*pos), total, i == s->selected);
	}
	return out;
}

static XtkEl *thread_list_pane(XtkUi *ui, InboxState const *s) {
	int     rtl_n = count_group(s->filter, true);
	int     ltr_n = count_group(s->filter, false);
	int     total = rtl_n + ltr_n;
	int     cap   = total + (rtl_n > 0 ? 1 : 0) + (ltr_n > 0 ? 1 : 0) + ((rtl_n > 0 && ltr_n > 0) ? 1 : 0);
	XtkEl **items = xtk_children_alloc(ui, cap);
	int     out   = 0;
	int     pos   = 0;
	out
	  = append_group(ui, s, true, rtl_n, "grp-rtl", xtk_fmt(ui, "RTL Languages (%d)", rtl_n), items, out, &pos, total);
	out
	  = append_group(ui, s, false, ltr_n, "grp-ltr", xtk_fmt(ui, "LTR Languages (%d)", ltr_n), items, out, &pos, total);
	( void ) out;
	return xtk_sized(
	  xtk_scroll(
		ui, (XtkScrollDesc) {0},
		xtk_kids(xtk_column(ui, (XtkStackDesc) {.gap = 6, .align = XENT_FLEX_ALIGN_STRETCH}, items))
	  ),
	  388.0f, NAN
	);
}

static XtkEl *reading_pane(XtkUi *ui, InboxState const *s) {
	InboxThread const *t     = &kInboxThreads [s->selected];
	XentDirection      flow  = t->rtl ? XENT_DIRECTION_RTL : XENT_DIRECTION_LTR;
	char const        *reply = inbox_reply_text(s, s->selected);
	XtkEl             *head  = xtk_card(
	  ui,
	  (XtkStackDesc) {
		.gap = 12, .padding = {16, 16, 16, 16},
             .align = XENT_FLEX_ALIGN_STRETCH, .flow = flow
    },
	  xtk_kids(xtk_row(
		ui, (XtkStackDesc) {.gap = 12, .align = XENT_FLEX_ALIGN_CENTER},
		xtk_kids(
		  xtk_avatar(ui, (XtkPersonPictureDesc) {.display_name = t->sender, .initials = t->initials, .size = 44.0f}),
		  xtk_grow(
			xtk_column(
			  ui, (XtkStackDesc) {.gap = 2, .align = XENT_FLEX_ALIGN_STRETCH, .flow = flow},
			  xtk_kids(
				xtk_lang(
				  ui, xtk_text(ui, t->subject, (XtkTextDesc) {.size = 18, .weight = XTK_FONT_SEMI_BOLD}), t->lang
				),
				xtk_lang(
				  ui,
				  xtk_text(
					ui, xtk_fmt(ui, "%s · %s · %s", t->sender, t->script, t->timestamp), (XtkTextDesc) {.size = 12}
				  ),
				  t->lang
				)
			  )
			),
			1.0f
		  )
		)
	  ))
	);
	XtkEl *body = xtk_card(
	  ui,
	  (XtkStackDesc) {
		.gap = 10, .padding = {18, 18, 18, 18},
             .align = XENT_FLEX_ALIGN_STRETCH, .flow = flow
    },
	  xtk_kids(xtk_lang(
		ui,
		xtk_automation(
		  ui, xtk_text(ui, t->body, (XtkTextDesc) {.size = 17, .selectable = true}),
		  &(XtkAutomation) {.id = "thread-body", .name = "Message body"}
		),
		t->lang
	  ))
	);
	XtkEl *composer = xtk_card(
	  ui,
	  (XtkStackDesc) {
		.gap = 10, .padding = {16, 16, 16, 16},
             .align = XENT_FLEX_ALIGN_STRETCH, .flow = flow
    },
	  xtk_kids(
		xtk_text(ui, xtk_fmt(ui, "Reply (%s)", t->lang), (XtkTextDesc) {.size = 13, .weight = XTK_FONT_SEMI_BOLD}),
		xtk_lang(
		  ui,
		  xtk_automation(
			ui,
			xtk_sized(
			  xtk_textbox(
				ui, "Write a multiline reply…",
				(XtkTextBoxDesc) {.content = reply, .multiline = true, .change = xtk_msg(MSG_EDIT_REPLY)}
			  ),
			  NAN, 118.0f
			),
			&(XtkAutomation) {.id = "reply-box", .name = xtk_fmt(ui, "Reply editor %s", t->lang)}
		  ),
		  t->lang
		),
		xtk_row(
		  ui, (XtkStackDesc) {.gap = 8, .justify = XENT_FLEX_JUSTIFY_END},
		  xtk_kids(xtk_automation(
			ui,
			xtk_button(
			  ui, "Send Reply",
			  (XtkButtonDesc) {.style = XTK_BUTTON_ACCENT, .icon = "Send", .click = xtk_msg(MSG_SEND_REPLY)}
			),
			&(XtkAutomation) {.id = "btn-send", .name = "Send Reply", .access_key = "S"}
		  ))
		)
	  )
	);
	return xtk_grow(
	  xtk_automation(
		ui,
		xtk_scroll(
		  ui, (XtkScrollDesc) {0},
		  xtk_kids(
			xtk_column(ui, (XtkStackDesc) {.gap = 12, .align = XENT_FLEX_ALIGN_STRETCH}, xtk_kids(head, body, composer))
		  )
		),
		&(XtkAutomation) {.id = "reading-pane", .name = "Message Reader", .landmark = XTK_LANDMARK_MAIN}
	  ),
	  1.0f
	);
}

static XtkEl *overlays_view(XtkUi *ui, InboxState const *s) {
	InboxThread const *t = &kInboxThreads [s->selected];
	return xtk_column(
	  ui, (XtkStackDesc) {0},
	  xtk_kids(
		xtk_dialog(
		  ui, "Confirm Dispatch",
		  (XtkDialogDesc) {
			.open           = s->dialog_open,
			.primary        = "Send Now",
			.close          = "Cancel",
			.default_button = XTK_DIALOG_BUTTON_PRIMARY,
			.result         = xtk_msg(MSG_DIALOG_RESULT),
		  },
		  xtk_kids(xtk_lang(
			ui, xtk_text(ui, xtk_fmt(ui, "Send %s message to %s?", t->lang, t->sender), (XtkTextDesc) {.size = 14}),
			t->lang
		  ))
		),
		xtk_teachtip(
		  ui, "Keyboard & Screen Reader Ready",
		  (XtkTeachingTipDesc) {
			.open          = s->tip_open,
			.subtitle      = "Use Tab, Alt+R (Reply), Alt+D (Dispatch), Alt+S (Send), and Ctrl+Arrow across scripts.",
			.icon          = "Keyboard",
			.action_text   = "Got it",
			.action_accent = true,
			.untargeted    = true,
			.on_action     = xtk_msg(MSG_TIP_ACTION),
			.close         = xtk_msg(MSG_TIP_CLOSE),
		  },
		  xtk_kids()
		)
	  )
	);
}

static XtkEl *inbox_view(XtkUi *ui, void *model) {
	InboxState const *s    = ( InboxState const * ) model;
	XentDirection     flow = s->rtl_workspace ? XENT_DIRECTION_RTL : XENT_DIRECTION_LTR;
	XtkEl            *bar
	  = s->status_open
	    ? xtk_automation(
			ui,
			xtk_infobar(
			  ui, "Status", s->status,
			  (XtkInfoBarDesc) {.severity = XTK_INFOBAR_SUCCESS, .closable = true, .close = xtk_msg(MSG_STATUS_CLOSE)}
			),
			&(XtkAutomation) {.id = "live-status", .live = XTK_LIVE_POLITE}
		  )
	    : NULL;
	XtkEl *main_area = xtk_grow(
	  xtk_row(
		ui, (XtkStackDesc) {.gap = 14, .align = XENT_FLEX_ALIGN_STRETCH},
		xtk_kids(thread_list_pane(ui, s), reading_pane(ui, s))
	  ),
	  1.0f
	);
	return xtk_grow(
	  xtk_column(
		ui,
		(XtkStackDesc) {
		  .gap = 12, .padding = {20, 16, 20, 16},
               .align = XENT_FLEX_ALIGN_STRETCH, .flow = flow
    },
		xtk_kids(
		  xtk_text(
			ui, "Project Xent — Global Editorial Inbox", (XtkTextDesc) {.size = 22, .weight = XTK_FONT_SEMI_BOLD}
		  ),
		  toolbar_view(ui, s), bar, main_area, overlays_view(ui, s)
		)
	  ),
	  1.0f
	);
}

static void on_start(FluxApp *app, void *user) {
	InboxState *s = ( InboxState * ) user;
	s->app        = app;
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmdLine, int showCmd) {
	( void ) hInst;
	( void ) hPrev;
	( void ) cmdLine;
	( void ) showCmd;

	flux_controls_all();
	InboxState state = {.dark_theme = true, .rtl_workspace = kInboxThreads [0].rtl};
	FluxAppCfg cfg   = {
	  .title    = L"Project Xent — Global Editorial Inbox",
	  .width    = 1240,
	  .height   = 800,
	  .theme    = FLUX_THEME_DARK,
	  .backdrop = FLUX_BACKDROP_MICA,
	  .on_start = on_start,
	  .user     = &state,
	};
	int rc = flux_run(&cfg, &state, inbox_update, inbox_view);
	inbox_free(&state);
	return rc;
}

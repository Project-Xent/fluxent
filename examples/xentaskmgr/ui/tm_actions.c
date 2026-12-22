#include "tm_app.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static bool switch_to_group(TmModel *m, TmProcInfo const *p) {
	if (tm_proc_switch_to(p->pid)) return true;
	for (int i = 0; i < m->snap->nproc; i++) {
		TmProcInfo const *q = &m->snap->procs [i];
		if (q->has_window && strcmp(q->disp_name, p->disp_name) == 0 && tm_proc_switch_to(q->pid)) return true;
	}
	return false;
}

static void open_affinity(TmModel *m, TmProcInfo const *p) {
	uint64_t pm = 0, sm = 0;
	if (!tm_proc_get_affinity(p->pid, &pm, &sm)) {
		tm_app_set_banner(m, XTK_INFOBAR_ERROR, "Unable to access or set process affinity");
		return;
	}
	m->aff_pid      = p->pid;
	m->aff_mask     = pm;
	m->aff_sys      = sm;
	m->aff_dlg_open = true;
	snprintf(m->aff_name, sizeof(m->aff_name), "%s", p->name);
}

static void affinity_check(TmModel *m, XtkMsg msg) {
	if (msg.i < 0) m->aff_mask = msg.b ? m->aff_sys : 0;
	else if (msg.i < 64 && msg.b) m->aff_mask |= 1ull << msg.i;
	else if (msg.i < 64) m->aff_mask &= ~(1ull << msg.i);
}

static void affinity_result(TmModel *m, int result) {
	m->aff_dlg_open = false;
	if (result != XTK_DIALOG_PRIMARY) return;
	if (!(m->aff_mask & m->aff_sys))
		tm_app_set_banner(m, XTK_INFOBAR_WARNING, "The process must have affinity with at least one processor.");
	else if (!tm_proc_set_affinity(m->aff_pid, m->aff_mask & m->aff_sys))
		tm_app_set_banner(m, XTK_INFOBAR_ERROR, "Unable to access or set process affinity");
}

static void toggle_uac(TmModel *m, TmProcInfo const *p) {
	if (strcmp(p->uac, "Not allowed") == 0) return;
	if (tm_proc_set_uac_virt(p->pid, strcmp(p->uac, "Enabled") != 0)) tm_worker_request_now();
	else tm_app_set_banner(m, XTK_INFOBAR_ERROR, "Unable to change UAC virtualization for this process.");
}

static void goto_services(TmModel *m, TmProcInfo const *p) {
	for (int i = 0; i < m->snap->nservice; i++) {
		if (m->snap->services [i].pid != p->pid) continue;
		snprintf(m->tbl_svc.sel_key, sizeof(m->tbl_svc.sel_key), "%s", m->snap->services [i].name);
		m->search [0] = 0;
		m->prev_page  = m->page;
		m->page       = PAGE_SERVICES;
		tm_app_rebuild_views(m);
		return;
	}
}

static void proc_action(TmModel *m, TmProcInfo const *p, TmMsgTag tag) {
	switch (tag) {
	case MSG_SWITCH_TO :
		if (switch_to_group(m, p)) tm_app_maybe_minimize(m);
		return;
	case MSG_PROC_DEBUG :
		if (!tm_proc_debug(p->pid)) tm_app_set_banner(m, XTK_INFOBAR_ERROR, "Unable to start the debugger.");
		return;
	case MSG_FEEDBACK :
		if (!tm_proc_feedback())
			tm_app_set_banner(m, XTK_INFOBAR_ERROR, "Unable to open feedback hub for selected process");
		return;
	case MSG_AFF_OPEN      : open_affinity(m, p); return;
	case MSG_UAC_VIRT      : toggle_uac(m, p); return;
	case MSG_GOTO_SERVICES : goto_services(m, p); return;
	default                : return;
	}
}

static TmUserInfo const *selected_user(TmModel const *m) {
	if (!m->snap || m->tbl_users.sel < 0 || m->tbl_users.sel >= m->nuser_rows) return NULL;
	TmUserRow const *r = &m->user_rows [m->tbl_users.sel];
	if (r->is_user) return &m->snap->users [r->user_idx];
	uint32_t sid = m->snap->procs [r->proc_idx].session_id;
	for (int i = 0; i < m->snap->nuser; i++)
		if (m->snap->users [i].session_id == sid) return &m->snap->users [i];
	return NULL;
}

static void open_user_dialog(TmModel *m, TmMsgTag tag) {
	TmUserInfo const *u = selected_user(m);
	if (!u) return;
	m->user_sid = u->session_id;
	snprintf(m->user_name, sizeof(m->user_name), "%s", u->name);
	if (tag == MSG_USER_CONNECT) {
		if (!tm_session_connect(u->session_id))
			tm_app_set_banner(m, XTK_INFOBAR_ERROR, "Unhandled error occurred while connecting.");
		return;
	}
	m->user_dlg = tag;
	if (tag == MSG_USER_MSG_OPEN) m->msg_title [0] = m->msg_text [0] = 0;
}

static void user_dialog_result(TmModel *m, int result) {
	TmMsgTag kind = m->user_dlg;
	m->user_dlg   = MSG_NONE;
	if (result != XTK_DIALOG_PRIMARY) return;
	char err [160];
	err [0] = 0;
	if (kind == MSG_USER_DISCONNECT && !tm_extra_disconnect_session(m->user_sid))
		snprintf(err, sizeof(err), "User %s (SessionId=%u) could not be disconnected.", m->user_name, m->user_sid);
	else if (kind == MSG_USER_SIGNOFF && !tm_session_logoff(m->user_sid))
		snprintf(err, sizeof(err), "User %s could not be signed out.", m->user_name);
	else if (kind == MSG_USER_MSG_OPEN && !tm_session_message(m->user_sid, m->msg_title, m->msg_text))
		snprintf(err, sizeof(err), "The message could not be sent to %s.", m->user_name);
	if (err [0]) tm_app_set_banner(m, XTK_INFOBAR_ERROR, err);
	else tm_worker_request_now();
}

static void copy_text(char *dst, size_t cap, XtkMsg msg) {
	snprintf(dst, cap, "%s", msg.ptr ? ( char const * ) msg.ptr : "");
}

static bool handle_user_msg(TmModel *m, XtkMsg msg) {
	switch (msg.tag) {
	case MSG_USER_DISCONNECT :
	case MSG_USER_SIGNOFF    :
	case MSG_USER_CONNECT    :
	case MSG_USER_MSG_OPEN   : open_user_dialog(m, ( TmMsgTag ) msg.tag); return true;
	case MSG_USER_DIALOG     : user_dialog_result(m, msg.i); return true;
	case MSG_USER_MSG_TITLE  : copy_text(m->msg_title, sizeof(m->msg_title), msg); return true;
	case MSG_USER_MSG_TEXT   : copy_text(m->msg_text, sizeof(m->msg_text), msg); return true;
	default                  : return false;
	}
}

static void reset_result(TmModel *m, int result) {
	m->reset_dlg_open = false;
	if (result != XTK_DIALOG_PRIMARY) return;
	tm_settings_defaults(&m->cfg);
	tm_settings_save(&m->cfg);
	tm_app_apply_theme(m->cfg.theme_mode);
	tm_app_apply_topmost(m->cfg.always_on_top);
	tm_worker_apply_settings(&m->cfg);
	tm_app_set_banner(m, XTK_INFOBAR_SUCCESS, "Reset completed");
}

static bool handle_settings_extra(TmModel *m, XtkMsg msg) {
	switch (msg.tag) {
	case MSG_SET_EXPAND :
		if (msg.i == 0) m->exp_wm = !m->exp_wm;
		else m->exp_lkd = !m->exp_lkd;
		return true;
	case MSG_SET_RESET        : m->reset_dlg_open = true; return true;
	case MSG_SET_RESET_DIALOG : reset_result(m, msg.i); return true;
	case MSG_FEEDBACK :
		if (!tm_proc_feedback()) tm_app_set_banner(m, XTK_INFOBAR_ERROR, "Unable to open feedback hub");
		return true;
	default : return false;
	}
}

bool tm_actions_handle(TmModel *m, XtkMsg msg) {
	if (handle_user_msg(m, msg) || handle_settings_extra(m, msg)) return true;
	switch (msg.tag) {
	case MSG_RES_DISK   : m->disk_percent = msg.i != 0; return true;
	case MSG_RES_NET    : m->net_percent = msg.i != 0; return true;
	case MSG_AFF_CHECK  : affinity_check(m, msg); return true;
	case MSG_AFF_DIALOG : affinity_result(m, msg.i); return true;
	default             : break;
	}
	if (msg.tag < MSG_SWITCH_TO || msg.tag > MSG_GOTO_SERVICES) return false;
	TmProcInfo const *p = tm_app_selected_proc(m);
	if (p) proc_action(m, p, ( TmMsgTag ) msg.tag);
	return true;
}

static XtkEl *affinity_dialog(XtkUi *ui, TmModel *m) {
	int n = 0;
	while (n < 64 && (m->aff_sys >> n)) n++;
	XtkEl **cpus = xtk_children_alloc(ui, n + 1);
	for (int i = 0; i < n; i++) {
		bool          avail = (m->aff_sys >> i) & 1u;
		XtkToggleDesc d
		  = {.checked = avail && ((m->aff_mask >> i) & 1u), .disabled = !avail, .change = xtk_msg_i(MSG_AFF_CHECK, i)};
		cpus [i] = xtk_sized(xtk_checkbox(ui, xtk_fmt(ui, "CPU %d", i), d), 110.0f, NAN);
	}
	cpus [n] = XTK_END;
	bool all = (m->aff_mask & m->aff_sys) == m->aff_sys;
	return xtk_dialog(
	  ui, "Processor affinity",
	  (XtkDialogDesc) {
		.open           = m->aff_dlg_open,
		.primary        = "OK",
		.close          = "Cancel",
		.default_button = XTK_DIALOG_BUTTON_PRIMARY,
		.result         = xtk_msg(MSG_AFF_DIALOG),
	  },
	  xtk_kids(xtk_column(
		ui, (XtkStackDesc) {.gap = 8.0f, .align = XENT_FLEX_ALIGN_STRETCH},
		xtk_kids(
		  xtk_text(
			ui, xtk_fmt(ui, "Which processors are allowed to run \"%s\"?", m->aff_name), (XtkTextDesc) {.size = 13.0f}
		  ),
		  xtk_checkbox(ui, "All Processors", (XtkToggleDesc) {.checked = all, .change = xtk_msg_i(MSG_AFF_CHECK, -1)}),
		  xtk_row(ui, (XtkStackDesc) {.gap = 4.0f, .wrap = XENT_FLEX_WRAP}, cpus)
		)
	  ))
	);
}

static XtkEl *message_body(XtkUi *ui, TmModel const *m) {
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 8.0f, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		xtk_text(ui, "Message title:", (XtkTextDesc) {.size = 13.0f}),
		xtk_textbox(ui, "", (XtkTextBoxDesc) {.content = m->msg_title, .change = xtk_msg(MSG_USER_MSG_TITLE)}),
		xtk_text(ui, "Message:", (XtkTextDesc) {.size = 13.0f}),
		xtk_sized(
		  xtk_textbox(
			ui, "", (XtkTextBoxDesc) {.content = m->msg_text, .multiline = true, .change = xtk_msg(MSG_USER_MSG_TEXT)}
		  ),
		  NAN, 120.0f
		)
	  )
	);
}

static XtkEl *user_dialog(XtkUi *ui, TmModel *m) {
	char const *title   = "Do you want to continue?";
	char const *primary = "Sign out user";
	char const *body    = "If you sign out a user, the user's unsaved data might be lost.";
	if (m->user_dlg == MSG_USER_DISCONNECT) {
		title   = "Are you sure you want to disconnect the selected user(s)?";
		primary = "Disconnect user";
		body    = xtk_fmt(ui, "%s will be disconnected.", m->user_name);
	}
	XtkEl *content = xtk_text(ui, body, (XtkTextDesc) {.size = 13.0f});
	if (m->user_dlg == MSG_USER_MSG_OPEN) {
		title   = xtk_fmt(ui, "Send message to %s", m->user_name);
		primary = "Send";
		content = message_body(ui, m);
	}
	return xtk_dialog(
	  ui, title,
	  (XtkDialogDesc) {
		.open           = m->user_dlg != MSG_NONE,
		.primary        = primary,
		.close          = "Cancel",
		.default_button = XTK_DIALOG_BUTTON_PRIMARY,
		.result         = xtk_msg(MSG_USER_DIALOG),
	  },
	  xtk_kids(content)
	);
}

void tm_actions_dialogs(XtkUi *ui, TmModel *m, XtkEl *out [2]) {
	out [0] = affinity_dialog(ui, m);
	out [1] = user_dialog(ui, m);
}

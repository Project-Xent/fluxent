#include "app.h"

#include <string.h>

static char const kReadonlyLog []
  = "Build log (read-only scrollable)\n"
    "[1/4] Configure llvm-mingw C23 target\n"
    "[2/4] Compile xent-core DirectWrite backend\n"
    "[3/4] Verify WinUI TextBox top alignment\n"
    "[4/4] Package 60fps composition assets\n"
    "Done: 0 warnings, 0 errors.";

static void page_textbox_sync(GalleryApp *g);

bool        page_textbox_build(PageBuild *b) {
	page_sync(b, page_textbox_sync);
	Model const *m      = &b->app->model;
	XtkNodeRef   parent = xtk_ref_local(b->content);

	page_header(b, parent, "TextBox", "A TextBox posts its content on every edit; the model decides what to keep.");
	{
		XtkNodeRef ex      = page_example(b, parent, "A simple TextBox.");
		PageDemo   demo    = page_demo(b, ex);
		XtkLocalId textbox = xtk_textbox_create(
		  b->txn, demo.items,
		  &(XtkTextBoxProps) {
			.set = XTK_TEXTBOX_W_MASK | XTK_TEXTBOX_TEXT_MASK | XTK_TEXTBOX_ENABLED_MASK | XTK_TEXTBOX_PLACEHOLDER_MASK,
			.w   = 300.0f,
			.text        = m->name,
			.enabled     = true,
			.placeholder = "Enter your name",
		  }
		);
		xtk_textbox_onchange(b->txn, xtk_ref_local(textbox), page_post, page_bind(b, MSG_NAME));
		page_keep(b, MSG_NAME, textbox);
		XtkLocalId output = page_output(
		  b, demo.row, m->name && m->name [0] ? gallery_fmt(b->app, "Hello, %s!", m->name) : "Waiting for input…"
		);
		page_keepout(b, MSG_NAME, output);
	}
	{
		XtkNodeRef ex       = page_example(b, parent, "A PasswordBox hides what you type.");
		PageDemo   demo     = page_demo(b, ex);
		XtkLocalId password = xtk_password_create(
		  b->txn, demo.items,
		  &(XtkInputProps) {
			.set         = XTK_INPUT_W_MASK | XTK_INPUT_ENABLED_MASK | XTK_INPUT_PLACEHOLDER_MASK,
			.w           = 300.0f,
			.enabled     = true,
			.placeholder = "Enter a password",
		  }
		);
		xtk_password_onchange(b->txn, xtk_ref_local(password), page_post, page_bind(b, MSG_PASSWORD));
		page_keep(b, MSG_PASSWORD, password);
		XtkLocalId output = page_output(
		  b, demo.row, gallery_fmt(b->app, "%d character%s", m->pass_chars, m->pass_chars == 1 ? "" : "s")
		);
		page_keepout(b, MSG_PASSWORD, output);
	}
	{
		XtkNodeRef ex    = page_example(b, parent, "A multiline TextBox.");
		PageDemo   demo  = page_demo(b, ex);
		XtkLocalId notes = xtk_textbox_create(
		  b->txn, demo.items,
		  &(XtkTextBoxProps) {
			.set         = XTK_TEXTBOX_W_MASK
		                 | XTK_TEXTBOX_H_MASK
		                 | XTK_TEXTBOX_TEXT_MASK
		                 | XTK_TEXTBOX_ENABLED_MASK
		                 | XTK_TEXTBOX_PLACEHOLDER_MASK
		                 | XTK_TEXTBOX_MULTILINE_MASK,
			.w           = 380.0f,
			.h           = 120.0f,
			.text        = m->notes,
			.enabled     = true,
			.placeholder = "Enter notes (Enter inserts a newline)",
			.multiline   = true,
		  }
		);
		xtk_textbox_onchange(b->txn, xtk_ref_local(notes), page_post, page_bind(b, MSG_NOTES));
		page_keep(b, MSG_NOTES, notes);
		XtkLocalId output = page_output(
		  b, demo.row,
		  gallery_fmt(
			b->app, "%d character%s, %d line%s", m->note_chars, m->note_chars == 1 ? "" : "s", m->note_lines,
			m->note_lines == 1 ? "" : "s"
		  )
		);
		page_keepout(b, MSG_NOTES, output);
	}
	{
		XtkNodeRef ex   = page_example(b, parent, "A read-only multiline TextBox.");
		PageDemo   demo = page_demo(b, ex);
		xtk_textbox_create(
		  b->txn, demo.items,
		  &(XtkTextBoxProps) {
			.set       = XTK_TEXTBOX_W_MASK
		               | XTK_TEXTBOX_H_MASK
		               | XTK_TEXTBOX_TEXT_MASK
		               | XTK_TEXTBOX_ENABLED_MASK
		               | XTK_TEXTBOX_MULTILINE_MASK
		               | XTK_TEXTBOX_READONLY_MASK,
			.w         = 380.0f,
			.h         = 96.0f,
			.text      = kReadonlyLog,
			.enabled   = true,
			.multiline = true,
			.readonly  = true,
		  }
		);
		page_output(b, demo.row, "Scrollable read-only log");
	}
	{
		XtkNodeRef ex   = page_example(b, parent, "Controlled selection and paste notification.");
		PageDemo   demo = page_demo(b, ex);
		XtkLocalId selb = xtk_textbox_create(
		  b->txn, demo.items,
		  &(XtkTextBoxProps) {
			.set         = XTK_TEXTBOX_W_MASK
		                 | XTK_TEXTBOX_TEXT_MASK
		                 | XTK_TEXTBOX_ENABLED_MASK
		                 | XTK_TEXTBOX_PLACEHOLDER_MASK
		                 | XTK_TEXTBOX_SELSTART_MASK
		                 | XTK_TEXTBOX_SELLENGTH_MASK,
			.w           = 340.0f,
			.text        = m->tb_sel_text,
			.enabled     = true,
			.placeholder = "Select or paste here",
			.selstart    = m->tb_sel_start,
			.sellength   = m->tb_sel_len,
		  }
		);
		xtk_textbox_onchange(b->txn, xtk_ref_local(selb), page_post, page_bind(b, MSG_TB_SEL_TEXT));
		xtk_textbox_onselection(b->txn, xtk_ref_local(selb), page_post, page_bind(b, MSG_TB_SEL_CHANGE));
		xtk_textbox_onpaste(b->txn, xtk_ref_local(selb), page_post, page_bind(b, MSG_TB_PASTE));
		page_keep(b, MSG_TB_SEL_TEXT, selb);
		XtkLocalId btn = xtk_button_create(
		  b->txn, demo.items,
		  &(XtkButtonProps) {
			.set = XTK_BUTTON_TEXT_MASK | XTK_BUTTON_ENABLED_MASK, .text = "Select first 5", .enabled = true}
		);
		xtk_button_oninvoke(b->txn, xtk_ref_local(btn), page_post, page_bind(b, MSG_TB_SEL_FIVE));
		XtkLocalId output = page_output(
		  b, demo.row,
		  gallery_fmt(b->app, "Selection: %d, %d | Pastes: %d", m->tb_sel_start, m->tb_sel_len, m->tb_paste_count)
		);
		page_keepout(b, MSG_TB_SEL_CHANGE, output);
	}
	return true;
}

static void page_textbox_sync(GalleryApp *g) {
	char const *name
	  = g->model.name && g->model.name [0] ? gallery_fmt(g, "Hello, %s!", g->model.name) : "Waiting for input…";
	xtk_text_settext(
	  &g->scene, ( XtkCtrl ) g->live_output [MSG_NAME], name, ( uint32_t ) strlen(name), (XtkChangeStamp) {0}
	);
	char const *password = gallery_fmt(g, "%d character%s", g->model.pass_chars, g->model.pass_chars == 1 ? "" : "s");
	xtk_text_settext(
	  &g->scene, ( XtkCtrl ) g->live_output [MSG_PASSWORD], password, ( uint32_t ) strlen(password),
	  (XtkChangeStamp) {0}
	);
	char const *notes = gallery_fmt(
	  g, "%d character%s, %d line%s", g->model.note_chars, g->model.note_chars == 1 ? "" : "s", g->model.note_lines,
	  g->model.note_lines == 1 ? "" : "s"
	);
	xtk_text_settext(
	  &g->scene, ( XtkCtrl ) g->live_output [MSG_NOTES], notes, ( uint32_t ) strlen(notes), (XtkChangeStamp) {0}
	);
	char const *sel = gallery_fmt(
	  g, "Selection: %d, %d | Pastes: %d", g->model.tb_sel_start, g->model.tb_sel_len, g->model.tb_paste_count
	);
	xtk_text_settext(
	  &g->scene, ( XtkCtrl ) g->live_output [MSG_TB_SEL_CHANGE], sel, ( uint32_t ) strlen(sel), (XtkChangeStamp) {0}
	);
	static int seen_push;
	bool       push = g->model.tb_sel_push && seen_push != g->model.tb_sel_push;
	seen_push       = g->model.tb_sel_push;
	if (push) {
		flux_app_setfocus(g->flux, ( XtkCtrl ) g->live_control [MSG_TB_SEL_TEXT]);
		xtk_textbox_setselstart(
		  &g->scene, ( XtkCtrl ) g->live_control [MSG_TB_SEL_TEXT], g->model.tb_sel_start, (XtkChangeStamp) {0}
		);
		xtk_textbox_setsellength(
		  &g->scene, ( XtkCtrl ) g->live_control [MSG_TB_SEL_TEXT], g->model.tb_sel_len, (XtkChangeStamp) {0}
		);
	}
}

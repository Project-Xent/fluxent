#include "gallery.h"

static char const kReadonlyLog []
  = "Build log (read-only scrollable)\n"
    "[1/4] Configure llvm-mingw C23 target\n"
    "[2/4] Compile xent-core DirectWrite backend\n"
    "[3/4] Verify WinUI TextBox top alignment\n"
    "[4/4] Package 60fps composition assets\n"
    "Done: 0 warnings, 0 errors.";

XtkEl *page_textbox(XtkUi *ui, Model const *m) {
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(ui, "TextBox", "A TextBox posts its content on every edit; the model decides what to keep."),
		example(
		  ui, "A simple TextBox.",
		  demo_card(
			ui,
			xtk_sized(
			  xtk_textbox(ui, "Enter your name", (XtkTextBoxDesc) {.content = m->name, .change = xtk_msg(MSG_NAME)}),
			  300, NAN
			),
			m->name && m->name [0] ? xtk_fmt(ui, "Hello, %s!", m->name) : "Waiting for input…", NULL
		  )
		),
		example(
		  ui, "A PasswordBox hides what you type.",
		  demo_card(
			ui,
			xtk_sized(
			  xtk_password(
				ui, "Enter a password", (XtkTextBoxDesc) {.content = m->password, .change = xtk_msg(MSG_PASSWORD)}
			  ),
			  300, NAN
			),
			xtk_fmt(ui, "%d character%s", m->pass_chars, m->pass_chars == 1 ? "" : "s"), NULL
		  )
		),
		example(
		  ui, "A multiline TextBox.",
		  demo_card(
			ui,
			xtk_sized(
			  xtk_textbox(
				ui, "Enter notes (Enter inserts a newline)",
				(XtkTextBoxDesc) {.content = m->notes, .multiline = true, .change = xtk_msg(MSG_NOTES)}
			  ),
			  380, 120
			),
			xtk_fmt(
			  ui, "%d character%s, %d line%s", m->note_chars, m->note_chars == 1 ? "" : "s", m->note_lines,
			  m->note_lines == 1 ? "" : "s"
			),
			NULL
		  )
		),
		example(
		  ui, "A read-only multiline TextBox.",
		  demo_card(
			ui,
			xtk_sized(
			  xtk_textbox(ui, "", (XtkTextBoxDesc) {.content = kReadonlyLog, .multiline = true, .readonly = true}), 380,
			  96
			),
			"Scrollable read-only log", NULL
		  )
		)
	  )
	);
}

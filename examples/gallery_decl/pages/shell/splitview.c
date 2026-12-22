#include "gallery.h"

static char const *const kSplitModes [] = {"Inline", "CompactInline", "Overlay", "CompactOverlay"};
static char const *const kNavLabels []  = {"People", "Globe", "Message", "Mail"};

static XtkEl            *nav_row(XtkUi *ui, void *env, int index) {
	Model const *m    = env;
	XtkEl       *icon = xtk_fonticon(ui, kNavLabels [index], (XtkFontIconDesc) {0});
	XtkEl       *text = xtk_text(ui, kNavLabels [index], (XtkTextDesc) {0});
	if (m->split_right) {
		return xtk_row(
		  ui,
		  (XtkStackDesc) {
			.gap = 24, .align = XENT_FLEX_ALIGN_CENTER, .padding = {0, 0, 2, 0}
        },
		  xtk_kids(xtk_grow(text, 1.0f), icon)
		);
	}
	return xtk_row(
	  ui,
	  (XtkStackDesc) {
		.gap = 24, .align = XENT_FLEX_ALIGN_CENTER, .padding = {2, 0, 0, 0}
    },
	  xtk_kids(icon, text)
	);
}

static XtkEl *split_pane(XtkUi *ui, Model const *m) {
	return xtk_column(
	  ui,
	  (XtkStackDesc) {
		.gap = 12, .fill = true, .align = XENT_FLEX_ALIGN_STRETCH, .padding = {0, 12, 0, 0}
    },
	  xtk_kids(
		xtk_margin(
		  xtk_text(ui, "PANE CONTENT", (XtkTextDesc) {.size = 14, .weight = FLUX_FONT_SEMI_BOLD}),
		  (XentInsets) {60, 0, 0, 0}
		),
		xtk_grow(
		  xtk_list(
			ui,
			(XtkListDesc) {
			  .nitem  = 4,
			  .itemh  = 40.0f,
			  .item   = nav_row,
			  .env    = ( void * ) m,
			  .sel    = m->split_nav,
			  .select = xtk_msg(MSG_SPLIT_NAV),
			}
		  ),
		  1.0f
		)
	  )
	);
}

static XtkEl *split_content(XtkUi *ui, Model const *m) {
	char const *label = m->split_nav >= 0 ? xtk_fmt(ui, "%s Page", kNavLabels [m->split_nav]) : "";
	return xtk_column(
	  ui,
	  (XtkStackDesc) {
		.gap = 12, .padding = {12, 12, 0, 0}
    },
	  xtk_kids(
		xtk_text(ui, "SPLITVIEW CONTENT", (XtkTextDesc) {.size = 14, .weight = FLUX_FONT_SEMI_BOLD}),
		xtk_text(ui, label, (XtkTextDesc) {.size = 14})
	  )
	);
}

static XtkEl *option_header(XtkUi *ui, char const *label) { return xtk_text(ui, label, (XtkTextDesc) {.size = 14}); }

static XtkEl *options(XtkUi *ui, Model const *m) {
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 12, .align = XENT_FLEX_ALIGN_START},
	  xtk_kids(
		xtk_button(
		  ui, "IsPaneOpen",
		  (XtkButtonDesc) {
			.style = m->split_open ? XTK_BUTTON_ACCENT : XTK_BUTTON_STANDARD, .click = xtk_msg(MSG_SPLIT_TOGGLE)}
		),
		xtk_switch(
		  ui,
		  (XtkToggleDesc) {
			.checked     = m->split_right,
			.change      = xtk_msg(MSG_SPLIT_PLACE),
			.header      = "Placement",
			.on_content  = "Right",
			.off_content = "Left",
		  }
		),
		xtk_column(
		  ui, (XtkStackDesc) {.gap = 4},
		  xtk_kids(
			option_header(ui, "DisplayMode"),
			xtk_sized(
			  xtk_combo(
				ui, "",
				(XtkComboDesc) {
				  .items = kSplitModes, .nitem = 4, .sel = m->split_mode, .select = xtk_msg(MSG_SPLIT_MODE)}
			  ),
			  196.0f, NAN
			)
		  )
		),
		xtk_column(
		  ui, (XtkStackDesc) {.gap = 4},
		  xtk_kids(
			option_header(ui, "OpenPaneLength"), xtk_sized(
												   xtk_slider(
													 ui,
													 (XtkSliderDesc) {
													   .min    = 128.0f,
													   .max    = 500.0f,
													   .value  = m->split_open_len,
													   .step   = 8.0f,
													   .change = xtk_msg(MSG_SPLIT_OPENLEN)}
												   ),
												   196.0f, NAN
												 )
		  )
		),
		xtk_column(
		  ui, (XtkStackDesc) {.gap = 4},
		  xtk_kids(
			option_header(ui, "CompactPaneLength"), xtk_sized(
													  xtk_slider(
														ui,
														(XtkSliderDesc) {
														  .min    = 24.0f,
														  .max    = 128.0f,
														  .value  = m->split_compact_len,
														  .step   = 8.0f,
														  .change = xtk_msg(MSG_SPLIT_COMPACTLEN)}
													  ),
													  196.0f, NAN
													)
		  )
		),
		xtk_checkbox(
		  ui, "LightDismissOverlayMode: On",
		  (XtkToggleDesc) {.checked = m->split_scrim, .change = xtk_msg(MSG_SPLIT_SCRIM)}
		),
		xtk_text(ui, xtk_fmt(ui, "Pane events: %d", m->split_evts), (XtkTextDesc) {.size = 13})
	  )
	);
}

XtkEl *page_split_view(XtkUi *ui, Model const *m) {
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(
		  ui, "SplitView",
		  "A collapsible side pane beside main content: Inline and CompactInline "
		  "push the content; Overlay and CompactOverlay float the pane over it."
		),
		example(
		  ui, "A basic SplitView.",
		  xtk_row(
			ui, (XtkStackDesc) {.gap = 24, .wrap = XENT_FLEX_WRAP},
			xtk_kids(
			  xtk_sized(
				xtk_splitview(
				  ui,
				  (XtkSplitViewDesc) {
					.pane_open           = m->split_open,
					.change              = xtk_msg(MSG_SPLIT_OPEN),
					.display_mode        = m->split_mode,
					.pane_placement      = m->split_right ? XTK_SPLITVIEW_RIGHT : XTK_SPLITVIEW_LEFT,
					.open_pane_length    = m->split_open_len,
					.compact_pane_length = m->split_compact_len,
					.overlay_mode        = m->split_scrim ? XTK_LIGHT_DISMISS_ON : XTK_LIGHT_DISMISS_AUTO,
					.pane_opening        = xtk_msg(MSG_SPLIT_EVT),
					.pane_opened         = xtk_msg(MSG_SPLIT_EVT),
					.pane_closing        = xtk_msg(MSG_SPLIT_EVT),
					.pane_closed         = xtk_msg(MSG_SPLIT_EVT),
				  },
				  split_pane(ui, m), split_content(ui, m)
				),
				400.0f, 300.0f
			  ),
			  options(ui, m)
			)
		  )
		)
	  )
	);
}

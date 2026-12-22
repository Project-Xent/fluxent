#include "gallery.h"

XtkEl *page_dialog(XtkUi *ui, Model const *m) {
	static char const *const kResults [] = {"Cancelled", "Deleted", "Secondary"};
	char const *result = m->dialog_result >= 0 && m->dialog_result <= 2 ? kResults [m->dialog_result] : "(none yet)";
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(ui, "ContentDialog", "A modal dialog controlled by the model: open while a flag is true."),
		example(
		  ui, "A dialog with Delete / Cancel buttons, enabled toggles, FullSizeDesired, and cancellable Closing.",
		  demo_card(
			ui,
			xtk_column(
			  ui, (XtkStackDesc) {.gap = 8},
			  xtk_kids(
				xtk_button(ui, "Show dialog", (XtkButtonDesc) {.click = xtk_msg(MSG_DIALOG_OPEN)}),
				xtk_checkbox(
				  ui, "IsPrimaryButtonEnabled",
				  (XtkToggleDesc) {.checked = m->dialog_primary_en, .change = xtk_msg(MSG_DIALOG_PRIMARY_EN)}
				),
				xtk_checkbox(
				  ui, "FullSizeDesired", (XtkToggleDesc) {.checked = m->dialog_full, .change = xtk_msg(MSG_DIALOG_FULL)}
				),
				xtk_checkbox(
				  ui, "Cancel Closing event",
				  (XtkToggleDesc) {.checked = m->dialog_lock, .change = xtk_msg(MSG_DIALOG_LOCK)}
				)
			  )
			),
			xtk_fmt(ui, "Last result: %s | Closing events: %d", result, m->dialog_closings), NULL
		  )
		),
		xtk_dialog(
		  ui, "Delete file?",
		  (XtkDialogDesc) {
			.open           = m->dialog_open,
			.primary        = "Delete",
			.secondary      = "Archive",
			.close          = "Cancel",
			.default_button = XTK_DIALOG_BUTTON_CLOSE,
			.no_primary     = !m->dialog_primary_en,
			.full_size      = m->dialog_full,
			.cancel_close   = m->dialog_lock,
			.closing        = xtk_msg(MSG_DIALOG_CLOSING),
			.result         = xtk_msg(MSG_DIALOG_RESULT)},
		  xtk_kids(
			xtk_text(ui, "This file will be permanently removed. This cannot be undone.", (XtkTextDesc) {.size = 14}),
			xtk_checkbox(
			  ui, "Cancel Closing event",
			  (XtkToggleDesc) {.checked = m->dialog_lock, .change = xtk_msg(MSG_DIALOG_LOCK)}
			)
		  )
		)
	  )
	);
}

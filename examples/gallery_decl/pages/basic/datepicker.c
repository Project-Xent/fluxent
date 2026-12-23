#include "gallery.h"

static char const *date_text(XtkUi *ui, int date) {
	if (date == 0) return "(no date)";
	return xtk_fmt(ui, "Picked: %04d-%02d-%02d", date / 10000, date / 100 % 100, date % 100);
}

XtkEl *page_date_picker(XtkUi *ui, Model const *m) {
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(
		  ui, "DatePicker",
		  "A button that shows the date in the system locale's order. It opens a flyout of looping selectors, and "
		  "the date is only committed when the check button (or Enter) accepts it."
		),
		example(
		  ui, "A DatePicker with nullable SelectedDate. Clear resets it to empty placeholders.",
		  demo_card(
			ui,
			xtk_row(
			  ui, (XtkStackDesc) {.gap = 12, .align = XENT_FLEX_ALIGN_END},
			  xtk_kids(
				xtk_date_picker(
				  ui,
				  (XtkDatePickerDesc) {
					.header = "Pick a date", .date = m->date_pick, .change = xtk_msg(MSG_DATE_PICKER)}
				),
				xtk_button(ui, "Clear date", (XtkButtonDesc) {.click = xtk_msg(MSG_DATE_CLEAR)})
			  )
			),
			date_text(ui, m->date_pick), NULL
		  )
		),
		example(
		  ui, "Column visibility, custom format templates, and CalendarIdentifier.",
		  demo_card(
			ui,
			xtk_row(
			  ui, (XtkStackDesc) {.gap = 16, .wrap = true},
			  xtk_kids(
				xtk_date_picker(
				  ui,
				  (XtkDatePickerDesc) {
					.header       = "Card expiry (Month / Year)",
					.date         = xtk_date(2028, 9, 1),
					.hide_day     = true,
					.month_format = "{month.abbreviated}",
					.year_format  = "{year.full}"}
				),
				xtk_date_picker(
				  ui,
				  (XtkDatePickerDesc) {
					.header = "JapaneseCalendar", .date = xtk_date(2026, 5, 1), .calendar_id = "JapaneseCalendar"}
				)
			  )
			),
			NULL, NULL
		  )
		),
		example(
		  ui, "With no date each column shows its name.",
		  demo_card(ui, xtk_date_picker(ui, (XtkDatePickerDesc) {.header = "Birthday"}), NULL, NULL)
		),
		example(
		  ui, "Years are limited to a range with MinYear and MaxYear.",
		  demo_card(
			ui,
			xtk_date_picker(
			  ui,
			  (XtkDatePickerDesc) {
				.header = "2024 to 2030", .date = xtk_date(2027, 6, 15), .minyear = 2024, .maxyear = 2030}
			),
			NULL, NULL
		  )
		),
		example(
		  ui, "A disabled DatePicker.",
		  demo_card(
			ui,
			xtk_date_picker(
			  ui, (XtkDatePickerDesc) {.header = "Disabled", .date = xtk_date(2026, 10, 12), .disabled = true}
			),
			NULL, NULL
		  )
		)
	  )
	);
}

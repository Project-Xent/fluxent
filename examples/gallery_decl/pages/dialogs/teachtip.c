#include "gallery.h"

XtkEl *page_teaching_tip(XtkUi *ui, Model const *m) {
	static char const *const kHeroNames [] = {"Auto", "Top", "Bottom"};
	char const              *status        = m->tip_open ? "Tip is open." : "Tip is closed.";
	return xtk_column(
	  ui,
	  (XtkStackDesc) {
		.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH
    },
	  xtk_kids(
		page_header(ui, "TeachingTip", "A lightweight teaching surface with subtitle, action, and close affordances."),
		example(
		  ui, "TeachingTip with HeroContent, custom Content, and ShouldConstrainToRootBounds.",
		  demo_card(
			ui,
			xtk_column(
			  ui, (XtkStackDesc) {.gap = 8},
			  xtk_kids(
				xtk_row(
				  ui, (XtkStackDesc) {.gap = 8},
				  xtk_kids(
					xtk_button(
					  ui, m->tip_open ? "Hide tip" : "Show tip", (XtkButtonDesc) {.click = xtk_msg(MSG_TIP_OPEN)}
					),
					xtk_button(
					  ui, xtk_fmt(ui, "Hero: %s", kHeroNames [m->tip_hero_place]),
					  (XtkButtonDesc) {.click = xtk_msg(MSG_TIP_HERO_PLACE)}
					)
				  )
				),
				xtk_checkbox(
				  ui, "Unconstrained to window bounds",
				  (XtkToggleDesc) {.checked = m->tip_unconstrain, .change = xtk_msg(MSG_TIP_UNCONSTRAIN)}
				)
			  )
			),
			status, NULL
		  )
		),
		xtk_teachtip(
		  ui, "Welcome to FluXent",
		  (XtkTeachingTipDesc) {
			.open           = m->tip_open,
			.subtitle       = "Explore the WinUI 3 control gallery.",
			.icon           = "Lightbulb",
			.action_text    = "Got it",
			.action_accent  = true,
			.untargeted     = true,
			.unconstrained  = m->tip_unconstrain,
			.hero_placement = ( XtkTeachTipHeroPlacement ) m->tip_hero_place,
			.on_action      = xtk_msg(MSG_TIP_ACTION),
			.close          = xtk_msg(MSG_TIP_CLOSE),
		  },
		  xtk_kids(
			xtk_teachtip_hero(
			  ui, xtk_style(
					ui,
					xtk_column(
					  ui, (XtkStackDesc) {.padding = {12, 12, 12, 12}, .align = XENT_FLEX_ALIGN_CENTER},
					  xtk_kids(xtk_text(ui, "HERO BANNER", (XtkTextDesc) {.size = 12, .weight = FLUX_FONT_SEMI_BOLD}))
					),
					&(XtkStyle) {.mask = XTK_STYLE_BACKGROUND, .background = flux_color_rgba(0x00, 0x78, 0xd4, 0x33)}
				  )
			),
			xtk_text(ui, "Custom body content inside MainContentPresenter.", (XtkTextDesc) {.size = 12})
		  )
		),
		example(
		  ui, "Tip events.",
		  xtk_card(
			ui, (XtkStackDesc) {0},
			xtk_kids(xtk_text(
			  ui, xtk_fmt(ui, "Action clicks: %d. Last close reason: %d.", m->tip_actions, m->tip_close_reason),
			  (XtkTextDesc) {.size = 13}
			))
		  )
		)
	  )
	);
}

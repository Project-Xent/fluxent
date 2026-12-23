#include "app.h"
#include <string.h>

static void page_toggle_sync(GalleryApp *g);

bool        page_toggle_build(PageBuild *b) {
	page_sync(b, page_toggle_sync);
	Model const *m      = &b->app->model;
	XtkNodeRef   parent = xtk_ref_local(b->content);
	page_header(
	  b, parent, "ToggleSwitch", "Use a ToggleSwitch for binary on/off settings that take effect immediately."
	);
	{
		XtkNodeRef ex   = page_example(b, parent, "A simple ToggleSwitch.");
		PageDemo   demo = page_demo(b, ex);
		XtkLocalId sw   = xtk_switch_create(
		  b->txn, demo.items, &(XtkToggleProps) {.set = XTK_TOGGLE_CHECKED_MASK, .checked = m->light_on}
		);
		xtk_switch_onchange(b->txn, xtk_ref_local(sw), page_post, page_bind(b, MSG_LIGHT));
		page_keep(b, MSG_LIGHT, sw);
		XtkLocalId output = page_output(b, demo.row, m->light_on ? "The lights are on." : "The lights are off.");
		page_keepout(b, MSG_LIGHT, output);
	}
	{
		XtkNodeRef ex   = page_example(b, parent, "A ToggleSwitch with custom Header, OnContent, and OffContent.");
		PageDemo   demo = page_demo(b, ex);
		XtkLocalId sw   = xtk_switch_create(
		  b->txn, demo.items,
		  &(XtkToggleProps) {
			.set
		    = XTK_TOGGLE_CHECKED_MASK | XTK_TOGGLE_HEADER_MASK | XTK_TOGGLE_ONCONTENT_MASK | XTK_TOGGLE_OFFCONTENT_MASK,
			.checked    = m->work_on,
			.header     = "Toggle work",
			.oncontent  = "Working",
			.offcontent = "Do work",
		  }
		);
		xtk_switch_onchange(b->txn, xtk_ref_local(sw), page_post, page_bind(b, MSG_TOGGLESWITCH_CUSTOM));
		page_keep(b, MSG_TOGGLESWITCH_CUSTOM, sw);
		page_keepout(b, MSG_TOGGLESWITCH_CUSTOM, page_output(b, demo.row, m->work_on ? "Working" : "Do work"));
	}
	return true;
}

static void page_toggle_sync(GalleryApp *g) {
	char const *out = g->model.light_on ? "The lights are on." : "The lights are off.";
	xtk_switch_setchecked(&g->scene, ( XtkCtrl ) g->live_control [MSG_LIGHT], g->model.light_on, (XtkChangeStamp) {0});
	xtk_switch_setchecked(
	  &g->scene, ( XtkCtrl ) g->live_control [MSG_TOGGLESWITCH_CUSTOM], g->model.work_on, (XtkChangeStamp) {0}
	);
	xtk_text_settext(
	  &g->scene, ( XtkCtrl ) g->live_output [MSG_LIGHT], out, ( uint32_t ) strlen(out), (XtkChangeStamp) {0}
	);
	char const *work = g->model.work_on ? "Working" : "Do work";
	xtk_text_settext(
	  &g->scene, ( XtkCtrl ) g->live_output [MSG_TOGGLESWITCH_CUSTOM], work, ( uint32_t ) strlen(work),
	  (XtkChangeStamp) {0}
	);
}

#include "app.h"

static char const *const kChoices [] = {
  "(nothing yet)", "Send email", "Open calendar", "Print", "File > New", "File > Open...", "File > Exit", "Edit > Undo",
  "Edit > Redo", "Help > About"};

typedef struct MenuEntry {
	char const *text;
	char const *icon;
	int         choice;
	char const *accel;
} MenuEntry;

static char const *choice_text(GalleryApp *g) {
	return gallery_fmt(
	  g, "Last choice: %s | Wrap: %s | Zoom: %d%%", kChoices [g->model.menu_choice], g->model.menu_wrap ? "On" : "Off",
	  100 + g->model.menu_zoom * 25
	);
}

static char const *drop_text(GalleryApp *g) {
	return gallery_fmt(g, "Last choice: %s", kChoices [g->model.drop_choice]);
}

static char const *flyout_text(GalleryApp *g) {
	return gallery_fmt(g, "Flyout open: %s | Events: %d", g->model.flyout_open ? "yes" : "no", g->model.flyout_evts);
}

static char const *repeat_text(GalleryApp *g) {
	return gallery_fmt(g, "Fired %d time%s", g->model.repeats, g->model.repeats == 1 ? "" : "s");
}

static void menus_sync(GalleryApp *g) {
	gallery_settext(g, g->live_output [MSG_MENU], choice_text(g));
	gallery_settext(g, g->live_output [MSG_DROPDOWN], drop_text(g));
	gallery_settext(g, g->live_output [MSG_REPEAT], repeat_text(g));
	gallery_settext(g, g->live_output [MSG_FLYOUT_OPENED], flyout_text(g));
	xtk_flyout_setopen(&g->scene, g->live_control [MSG_FLYOUT_OPENED], g->model.flyout_open, (XtkChangeStamp) {0});
	xtk_menuitem_setchecked(&g->scene, g->live_extra [0], g->model.menu_wrap, (XtkChangeStamp) {0});
	for (int i = 0; i < 3; i++)
		xtk_menuitem_setchecked(&g->scene, g->live_extra [1 + i], g->model.menu_zoom == i, (XtkChangeStamp) {0});
}

static void menu_entries(PageBuild *b, XtkNodeRef menu, int tag, MenuEntry const *entries, int count) {
	for (int i = 0; i < count; i++) {
		XtkLocalId item = xtk_menuitem_create(
		  b->txn, menu,
		  &(XtkItemProps) {
			.set   = (entries [i].text ? XTK_ITEM_TEXT_MASK : 0u)
		           | (entries [i].icon ? XTK_ITEM_ICON_MASK : 0u)
		           | (entries [i].accel ? XTK_ITEM_ACCEL_MASK : 0u),
			.text  = entries [i].text,
			.icon  = entries [i].icon,
			.accel = entries [i].accel,
		  }
		);
		if (entries [i].text)
			xtk_menuitem_oninvoke(b->txn, xtk_ref_local(item), page_post, page_bind_i(b, tag, entries [i].choice));
	}
}

static void menubar_menu(PageBuild *b, XtkNodeRef bar, char const *title, MenuEntry const *entries, int count) {
	XtkLocalId menu = xtk_menufly_create(b->txn, bar, &(XtkOverlayProps) {.set = XTK_OVERLAY_TEXT_MASK, .text = title});
	menu_entries(b, xtk_ref_local(menu), MSG_MENU, entries, count);
}

static void menubar_example(PageBuild *b, XtkNodeRef parent) {
	static MenuEntry const kFile [] = {
	  {"New", NULL, 4, "Ctrl+N"},
	  {"Open...", NULL, 5, "Ctrl+O"},
	  {0},
	  {"Exit", NULL, 6, NULL},
	};
	static MenuEntry const kEdit [] = {
	  {"Undo", "Undo", 7, "Ctrl+Z"},
	  {"Redo", "Redo", 8, "Ctrl+Y"},
	};
	static MenuEntry const kHelp [] = {
	  {"About", NULL, 9, NULL},
	};
	XtkNodeRef card = xtk_ref_local(ui_card(
	  b->txn, page_example(b, parent, "A MenuBar with File / Edit / Help menus."), 12.0f, XENT_FLEX_ALIGN_STRETCH, 16.0f
	));
	XtkNodeRef bar  = xtk_ref_local(xtk_menubar_create(b->txn, card, NULL));
	menubar_menu(b, bar, "File", kFile, 4);
	menubar_menu(b, bar, "Edit", kEdit, 2);
	{
		XtkLocalId view
		  = xtk_menufly_create(b->txn, bar, &(XtkOverlayProps) {.set = XTK_OVERLAY_TEXT_MASK, .text = "View"});
		XtkNodeRef vref = xtk_ref_local(view);
		XtkLocalId wrap = xtk_menuitem_create(
		  b->txn, vref,
		  &(XtkItemProps) {
			.set      = XTK_ITEM_TEXT_MASK | XTK_ITEM_MENUKIND_MASK | XTK_ITEM_CHECKED_MASK | XTK_ITEM_ACCEL_MASK,
			.text     = "Word Wrap",
			.menukind = XTK_MENU_ITEM_TOGGLE,
			.checked  = b->app->model.menu_wrap,
			.accel    = "Alt+Z",
		  }
		);
		xtk_menuitem_onchange(b->txn, xtk_ref_local(wrap), page_post, page_bind(b, MSG_MENU_WRAP));
		page_keepx(b, 0, wrap);
		xtk_menuitem_create(b->txn, vref, NULL);
		static char const *const kZooms [] = {"100%", "125%", "150%"};
		for (int i = 0; i < 3; i++) {
			XtkLocalId z = xtk_menuitem_create(
			  b->txn, vref,
			  &(XtkItemProps) {
				.set  = XTK_ITEM_TEXT_MASK | XTK_ITEM_MENUKIND_MASK | XTK_ITEM_GROUPNAME_MASK | XTK_ITEM_CHECKED_MASK,
				.text = kZooms [i],
				.menukind  = XTK_MENU_ITEM_RADIO,
				.groupname = "zoom",
				.checked   = b->app->model.menu_zoom == i,
			  }
			);
			xtk_menuitem_oninvoke(b->txn, xtk_ref_local(z), page_post, page_bind_i(b, MSG_MENU_ZOOM, i));
			page_keepx(b, 1 + i, z);
		}
	}
	menubar_menu(b, bar, "Help", kHelp, 1);
	page_keepout(b, MSG_MENU, page_note(b, card, choice_text(b->app)));
}

static void dropdown_example(PageBuild *b, XtkNodeRef parent) {
	static MenuEntry const kActions [] = {
	  {"Send email", "Mail", 1, NULL},
	  {"Open calendar", "Forward", 2, NULL},
	  {0},
	  {"Print", "Print", 3, NULL},
	};
	PageDemo   demo = page_demo(b, page_example(b, parent, "A DropDownButton with a menu."));
	XtkLocalId drop
	  = xtk_dropdown_create(b->txn, demo.items, &(XtkButtonProps) {.set = XTK_BUTTON_TEXT_MASK, .text = "Actions"});
	menu_entries(b, xtk_ref_local(xtk_menufly_create(b->txn, xtk_ref_local(drop), NULL)), MSG_DROPDOWN, kActions, 4);
	page_keepout(b, MSG_DROPDOWN, page_output(b, demo.row, drop_text(b->app)));
}

bool page_menus_build(PageBuild *b) {
	page_sync(b, menus_sync);
	XtkNodeRef parent = xtk_ref_local(b->content);
	page_header(
	  b, parent, "Menus & links",
	  "MenuBar and DropDownButton open flyout menus; RepeatButton fires while held; HyperlinkButton opens a URL."
	);
	menubar_example(b, parent);
	dropdown_example(b, parent);
	{
		PageDemo demo
		  = page_demo(b, page_example(b, parent, "A custom Flyout with LightDismissOverlayMode and lifecycle events."));
		XtkLocalId btn = ui_button(b->txn, demo.items, "Open Flyout", NULL, XTK_BUTTON_STANDARD);
		XtkLocalId fly = xtk_flyout_create(
		  b->txn, xtk_ref_local(btn),
		  &(XtkOverlayProps) {
			.set         = XTK_OVERLAY_OPEN_MASK | XTK_OVERLAY_PLACEMENT_MASK | XTK_OVERLAY_OVERLAYMODE_MASK,
			.open        = b->app->model.flyout_open,
			.placement   = XTK_FLYOUT_PLACE_RIGHT,
			.overlaymode = XTK_LIGHT_DISMISS_ON,
		  }
		);
		xtk_flyout_onopening(b->txn, xtk_ref_local(fly), page_post, page_bind(b, MSG_FLYOUT_EVT));
		xtk_flyout_onopened(b->txn, xtk_ref_local(fly), page_post, page_bind(b, MSG_FLYOUT_OPENED));
		xtk_flyout_onclosing(b->txn, xtk_ref_local(fly), page_post, page_bind(b, MSG_FLYOUT_EVT));
		xtk_flyout_onclosed(b->txn, xtk_ref_local(fly), page_post, page_bind(b, MSG_FLYOUT_CLOSE));
		ui_text(b->txn, xtk_ref_local(fly), "Arbitrary controls inside a Flyout.", 13.0f, FLUX_FONT_REGULAR);
		page_button(b, xtk_ref_local(fly), "Dismiss", MSG_FLYOUT_CLOSE, 0);
		page_keep(b, MSG_FLYOUT_OPENED, fly);
		page_keepout(b, MSG_FLYOUT_OPENED, page_output(b, demo.row, flyout_text(b->app)));
	}
	{
		PageDemo   demo = page_demo(b, page_example(b, parent, "A RepeatButton keeps firing while pressed."));
		XtkLocalId rep  = xtk_repeat_create(
		  b->txn, demo.items, &(XtkButtonProps) {.set = XTK_BUTTON_TEXT_MASK, .text = "Click and hold"}
		);
		xtk_repeat_oninvoke(b->txn, xtk_ref_local(rep), page_post, page_bind(b, MSG_REPEAT));
		XtkLocalId slow = xtk_repeat_create(
		  b->txn, demo.items,
		  &(XtkButtonProps) {
			.set      = XTK_BUTTON_TEXT_MASK | XTK_BUTTON_DELAY_MASK | XTK_BUTTON_INTERVAL_MASK,
			.text     = "Slow repeat",
			.delay    = 800,
			.interval = 300,
		  }
		);
		xtk_repeat_oninvoke(b->txn, xtk_ref_local(slow), page_post, page_bind(b, MSG_REPEAT));
		page_keepout(b, MSG_REPEAT, page_output(b, demo.row, repeat_text(b->app)));
	}
	{
		XtkNodeRef ex   = page_example(b, parent, "A HyperlinkButton opens the project page.");
		XtkNodeRef card = xtk_ref_local(ui_card(b->txn, ex, 0.0f, XENT_FLEX_ALIGN_START, 16.0f));
		xtk_link_create(
		  b->txn, card,
		  &(XtkLinkProps) {
			.set  = XTK_LINK_TEXT_MASK | XTK_LINK_URL_MASK,
			.text = "FluXent on GitHub",
			.url  = "https://github.com/Project-Xent",
		  }
		);
	}
	return true;
}

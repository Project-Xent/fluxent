#ifndef MULTILANG_INBOX_H
#define MULTILANG_INBOX_H

#include <stdbool.h>
#include <xtk/xtk.h>

typedef enum InboxCategory
{
	CAT_ALL     = 0,
	CAT_RTL     = 1,
	CAT_BRAHMIC = 2,
} InboxCategory;

typedef enum InboxMsgTag
{
	MSG_NONE = 0,
	MSG_FILTER,
	MSG_SELECT_THREAD,
	MSG_TOGGLE_RTL_SHELL,
	MSG_TOGGLE_THEME,
	MSG_REPLY_PRIMARY,
	MSG_REPLY_MENU,
	MSG_EDIT_REPLY,
	MSG_SEND_REPLY,
	MSG_OPEN_DISPATCH,
	MSG_DIALOG_RESULT,
	MSG_TOGGLE_GUIDE,
	MSG_TIP_ACTION,
	MSG_TIP_CLOSE,
	MSG_STATUS_CLOSE,
} InboxMsgTag;

typedef struct InboxThread {
	char const   *lang;
	char const   *script;
	char const   *sender;
	char const   *initials;
	char const   *subject;
	char const   *body;
	char const   *reply_draft;
	char const   *timestamp;
	InboxCategory category;
	bool          rtl;
} InboxThread;

typedef struct FluxApp FluxApp;

typedef struct InboxState {
	FluxApp *app;
	int      selected;
	int      filter;
	bool     rtl_workspace;
	bool     dark_theme;
	bool     dialog_open;
	bool     tip_open;
	bool     status_open;
	char     status [160];
	char    *reply_bufs [16];
} InboxState;

extern InboxThread const kInboxThreads [];
extern int const         kInboxThreadCount;

bool                     inbox_matches_filter(int filter, InboxThread const *t);
int                      inbox_first_visible(int filter);
char const              *inbox_reply_text(InboxState const *s, int index);
void                     inbox_set_reply(InboxState *s, int index, char const *text);
void                     inbox_free(InboxState *s);

#endif

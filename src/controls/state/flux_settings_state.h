#ifndef FLUX_SETTINGS_STATE_H
#define FLUX_SETTINGS_STATE_H

#include <fluxent/flux_types.h>
#include <xtk/xtk_types.h>

#include <stdbool.h>
#include <stdint.h>
#include <xent/xent.h>

typedef struct FluxStore        FluxStore;
typedef struct FluxInput        FluxInput;
typedef struct FluxWindow       FluxWindow;
typedef struct FluxSettingsBody FluxSettingsBody;

typedef enum FluxSettingsPartKind
{
	FLUX_SETTINGS_ICON,
	FLUX_SETTINGS_TITLE,
	FLUX_SETTINGS_DESCRIPTION,
	FLUX_SETTINGS_ACTION,
	FLUX_SETTINGS_PART_COUNT,
} FluxSettingsPartKind;

typedef struct FluxSettingsPart {
	FluxSettingsBody    *body;
	char const          *text;
	FluxSettingsPartKind kind;
} FluxSettingsPart;

struct FluxSettingsBody {
	XentCtx         *ctx;
	FluxStore       *store;
	FluxInput       *input;
	FluxWindow      *window;

	XentNodeId       owner;
	XentNodeId       main;
	XentNodeId       top;
	XentNodeId       panel;
	XentNodeId       parts [FLUX_SETTINGS_PART_COUNT];
	XentNodeId       description;
	XentNodeId       content;

	char const      *action_tip;
	float            trailing;
	float            wrap_width;
	float            no_icon_width;
	float            width;
	XtkSettingsAlign align;
	bool             clickable;
	bool             hide_action;
	bool             item;
	bool             disabled;
	bool             has_content;
	bool             has_description;
};

typedef struct FluxSettingsLook {
	bool hovered;
	bool pressed;
	bool enabled;
} FluxSettingsLook;

bool             flux_settings_init(FluxSettingsBody *body);
void             flux_settings_release(FluxSettingsBody *body);
bool             flux_settings_sync(FluxSettingsBody *body, float width);
void             flux_settings_settext(FluxSettingsBody *body, FluxSettingsPartKind kind, char const *text);
void             flux_settings_setenabled(FluxSettingsBody *body, bool enabled);
FluxSettingsLook flux_settings_look(FluxSettingsBody const *body);
bool             flux_settings_edges(FluxSettingsBody const *body, bool *first, bool *last);

#endif

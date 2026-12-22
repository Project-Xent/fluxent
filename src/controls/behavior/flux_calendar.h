#ifndef FLUX_CALENDAR_H
#define FLUX_CALENDAR_H

#include <fluxent/flux_node_store.h>
#include <fluxent/flux_types.h>
#include <xent/xent_display.h>
#include <xtk/xtk.h>
#include <xtk/xtk_batch.h>

typedef struct FluxRenderCtx    FluxRenderCtx;
typedef struct FluxRenderSnap   FluxRenderSnap;
typedef struct FluxControlState FluxControlState;

enum
{
	FLUX_CAL_MONTH,
	FLUX_CAL_YEAR,
	FLUX_CAL_DECADE,
};

enum
{
	FLUX_CAL_NONE   = -1,
	FLUX_CAL_HEADER = -2,
	FLUX_CAL_PREV   = -3,
	FLUX_CAL_NEXT   = -4,
};

typedef struct FluxCalendarScroll {
	float  from, to;
	double start;
} FluxCalendarScroll;

typedef struct FluxCalendarFrozen {
	int scope_min, scope_max;
	int first, last;
} FluxCalendarFrozen;

typedef struct FluxCalendarState {
	XentCtx            *ctx;
	FluxStore          *store;
	XentNodeId          node;
	int                 min_date, max_date;
	int                 mode;
	int                 view;
	int                 first_day;
	int                 weeks_in_view;
	int                 displayed;
	bool                out_of_scope_enabled;
	bool                today_highlighted;
	bool                group_label;
	char                day_of_week_format [64];
	float               row [3];
	FluxCalendarScroll  scroll;
	FluxCalendarFrozen  frozen;
	int                 realized_first, realized_last;
	bool                wheel_free;
	double              wheel_last;
	int                 old_view;
	double              view_since;
	double              header_since;
	int                 hover, pressed;
	int                 focus;
	bool                focus_visual;
	float               header_line, caption_line, nav_line;
	XentSize            item [3];
	char                weekday [7][16];
	char                uia_value [128];
	int                *selected;
	size_t              selected_count, selected_capacity;
	int                *blackout;
	size_t              blackout_count;
	XtkCalendarDensity *densities;
	size_t              density_count;
} FluxCalendarState;

typedef struct FluxCalendarSnap {
	FluxCalendarState const *data;
} FluxCalendarSnap;

XentNodeId flux_calendar_init(XentCtx *ctx, FluxStore *store);
void       flux_calendar_retarget(XentCtx *ctx, FluxStore *store, XentNodeId node);
bool       flux_calendar_set(FluxStore *store, XentNodeId node, XtkPropertyId property, XtkValue const *value);
void       flux_calendar_snapshot(FluxCalendarSnap *out, FluxCalendarState const *data);
uint32_t   flux_calendar_frame(XentCtx *ctx, FluxStore *store, XentNodeId node, struct FluxNodeRec *nd);
void       flux_calendar_report(FluxStore *store, XentNodeId node);
bool       flux_calendar_handlewheel(FluxStore *store, XentNodeId node, float wheel_y);

int        flux_calendar_size(FluxCalendarState const *d, int view);
int        flux_calendar_start(FluxCalendarState const *d, int view);
int        flux_calendar_dateat(FluxCalendarState const *d, int view, int index);
int        flux_calendar_indexof(FluxCalendarState const *d, int view, int date);
float      flux_calendar_rowpos(FluxCalendarState const *d, int view, double now);
bool       flux_calendar_selected(FluxCalendarState const *d, int date);
bool       flux_calendar_blackout(FluxCalendarState const *d, int date);
XtkCalendarDensity const *flux_calendar_density(FluxCalendarState const *d, int date);
bool                      flux_calendar_today(int view, int date);
bool                      flux_calendar_outofscope(FluxCalendarState const *d, int view, int index, double now);
void                      flux_calendar_header(FluxCalendarState const *d, double now, char *out, size_t size);
void                      flux_calendar_nav(FluxCalendarState const *d, double now, bool *before, bool *after);

XentDl                   *flux_calendar_record(
  FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds, FluxControlState const *state
);

#endif

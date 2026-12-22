#ifndef FLUX_PICKER_DATA_H
#define FLUX_PICKER_DATA_H

#include <fluxent/flux_types.h>
#include "runtime/flux_date_wheel.h"
#include "store/flux_node_rec.h"

#include <stdbool.h>
#include <xent/xent.h>

typedef struct FluxInput        FluxInput;
typedef struct FluxWindow       FluxWindow;
typedef struct FluxPickerFlyout FluxPickerFlyout;
typedef struct FluxPickerOps    FluxPickerOps;

#define FLUX_PICKER_COLUMNS  3

#define FLUX_DATE_PICKER_W   296.0f
#define FLUX_TIME_PICKER_W   242.0f

#define FLUX_PICKER_BUTTON_H 32.0f
#define FLUX_PICKER_HEADER_H 24.0f

typedef struct FluxPickerState {
	XentCtx             *ctx;
	FluxStore           *store;
	XentNodeId           root;
	FluxInput           *input;
	FluxWindow          *window;
	XentNodeId           overlay;

	FluxPickerOps const *ops;
	FluxPickerFlyout    *flyout;

	char const          *header;
	XentNodeId           button;

	char                 text [FLUX_PICKER_COLUMNS][64];
	float                weight [FLUX_PICKER_COLUMNS];
	bool                 left [FLUX_PICKER_COLUMNS];
	int                  columns;
	float                header_h;
	float                measured_width;
	float                button_h;
	bool                 has_value;
	int                  value;

	bool                 enabled;
	bool                 open;
	bool                 press_valid;
	bool                 press_on_button;

	void                 (*on_change)(void *ctx, int value);
	void                *on_change_ctx;
} FluxPickerState;

typedef struct FluxDatePickerState {
	FluxPickerState base;
	int             date;
	int             min_year;
	int             max_year;
	bool            visible [FLUX_PICKER_COLUMNS];
	char            format [FLUX_PICKER_COLUMNS][64];
	char            calendar_id [64];
	int             order [FLUX_PICKER_COLUMNS];
	int             cols [FLUX_PICKER_COLUMNS];
	int             col_count;
	FluxDateWheel  *wheel;
	FluxWheelRow    months [FLUX_WHEEL_MONTHS];
	FluxWheelRow    days [FLUX_WHEEL_DAYS];
	int             month_count, day_count;
	int             year, month, day;
	bool            loading;
} FluxDatePickerState;

typedef struct FluxTimePickerState {
	FluxPickerState base;
	int             minutes;
	int             clock;
	int             step;
	bool            h12;
	int             order [3];
	int             columns;
	int             hour, minute;
	bool            loading;
} FluxTimePickerState;

typedef struct FluxPickerCardState {
	int   columns;
	float weight [FLUX_PICKER_COLUMNS];
	float body_h;
	bool  time;
} FluxPickerCardState;

typedef FluxPickerCardState FluxPickerCardSnap;

typedef struct FluxPickerSnap {
	char const *header;
	char const *text [FLUX_PICKER_COLUMNS];
	float       weight [FLUX_PICKER_COLUMNS];
	int         columns;
	float       header_h;
	float       button_h;
	bool        has_value;
	bool        open;
	bool        pointer_on_button;
	bool        press_on_button;
	bool        left [FLUX_PICKER_COLUMNS];
} FluxPickerSnap;

#endif

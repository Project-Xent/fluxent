#ifndef FLUX_DATE_WHEEL_H
#define FLUX_DATE_WHEEL_H

#include <stdint.h>

enum
{
	FLUX_WHEEL_MONTHS = 16,
	FLUX_WHEEL_DAYS   = 40,
};

/** `date` is the Gregorian date a row starts on, `number` its number in the calendar. */
typedef struct FluxWheelRow {
	int     date;
	int32_t number;
} FluxWheelRow;

typedef struct FluxDateWheel FluxDateWheel;

/** Covers the calendar's own years from the one holding Jan 1 of min_year to the one holding Dec 31 of max_year. */
FluxDateWheel               *flux_datewheel_open(char const *calendar_id, int min_year, int max_year);
void                         flux_datewheel_close(FluxDateWheel *wheel);

int                          flux_datewheel_clamp(FluxDateWheel const *wheel, int date);
int                          flux_datewheel_years(FluxDateWheel const *wheel, FluxWheelRow const **rows);
int flux_datewheel_months(FluxDateWheel *wheel, int year, FluxWheelRow rows [FLUX_WHEEL_MONTHS]);
int flux_datewheel_days(FluxDateWheel *wheel, int month_date, FluxWheelRow rows [FLUX_WHEEL_DAYS]);

/** Last row that starts on or before `date`. */
int flux_datewheel_find(FluxWheelRow const *rows, int count, int date);
int flux_datewheel_findnumber(FluxWheelRow const *rows, int count, int32_t number);

#endif

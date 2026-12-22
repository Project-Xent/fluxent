#ifndef FLUX_TEXTBOX_DATA_H
#define FLUX_TEXTBOX_DATA_H

#include <fluxent/flux_types.h>

#include <stdbool.h>
#include <stdint.h>
#include <wchar.h>

typedef struct FluxTextBoxState {
	char const    *content;
	char const    *placeholder;
	char const    *font_family;
	float          font_size;
	FluxColor      text_color;
	FluxColor      placeholder_color;
	FluxColor      selection_color;
	uint32_t       cursor_position;
	uint32_t       selection_start;
	uint32_t       selection_end;
	float          scroll_offset_x;
	float          scroll_offset_y;
	uint32_t       max_length;
	uint32_t       mask_char;
	uint8_t        text_align;
	uint8_t        casing;
	uint8_t        reveal;
	bool           typed_from_empty;
	bool           enabled;
	bool           readonly;
	bool           multiline;
	bool           accepts_return;
	bool           wrap;
	bool           explicit_height;
	bool           combo_editor;
	bool           suggest_editor;
	float          query_reserve;

	wchar_t const *composition_text;
	uint32_t       composition_length;
	uint32_t       composition_cursor;

	void           (*on_change)(void *ctx, char const *text);
	void          *on_change_ctx;
	void           (*on_submit)(void *ctx);
	void          *on_submit_ctx;
} FluxTextBoxState;

typedef enum FluxCasing
{
	FLUX_CASING_NORMAL = 0,
	FLUX_CASING_LOWER  = 1,
	FLUX_CASING_UPPER  = 2,
} FluxCasing;

typedef enum FluxReveal
{
	FLUX_REVEAL_PEEK    = 0,
	FLUX_REVEAL_HIDDEN  = 1,
	FLUX_REVEAL_VISIBLE = 2,
} FluxReveal;

typedef enum FluxNBSpinPlacement
{
	FLUX_NB_SPIN_HIDDEN  = 0,
	FLUX_NB_SPIN_COMPACT = 1,
	FLUX_NB_SPIN_INLINE  = 2,
} FluxNBSpinPlacement;

typedef enum FluxNBValidation
{
	FLUX_NB_VALIDATE_OVERWRITE = 0,
	FLUX_NB_VALIDATE_DISABLED  = 1,
} FluxNBValidation;


#endif

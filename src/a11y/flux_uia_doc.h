#ifndef FLUX_UIA_DOC_H
#define FLUX_UIA_DOC_H

#include "a11y/flux_uia_object.h"
#include "controls/flux_module.h"
#include "text/flux_utf.h"

typedef struct UiaDoc {
	FluxUiaContext const *info;
	XentNodeId            node;
	int                   sub;
	FluxUiaText const    *hooks;
	FluxUiaTextView       view;
	FluxWideBuffer        wide;
	bool                  has_wide;
	uint32_t              len;
	FluxTextLine         *lines;
	uint32_t              nline;
	XentRect              rect;
	XentRect              seen;
	bool                  mirror;
} UiaDoc;

bool                flux_uiadoc_open(FluxUiaContext const *info, XentNodeId node, int sub, UiaDoc *doc);
void                flux_uiadoc_close(UiaDoc *doc);
FluxTextLayoutQuery flux_uiadoc_query(UiaDoc const *doc);
uint32_t            flux_uiadoc_next(UiaDoc const *doc, int unit, uint32_t pos);
uint32_t            flux_uiadoc_prev(UiaDoc const *doc, int unit, uint32_t pos);
void                flux_uiadoc_expand(UiaDoc const *doc, int unit, uint32_t pos, uint32_t *start, uint32_t *end);
uint32_t            flux_uiadoc_to16(UiaDoc const *doc, uint32_t utf8);
uint32_t            flux_uiadoc_to8(UiaDoc const *doc, uint32_t u16);
SAFEARRAY          *flux_uiadoc_rects(UiaDoc const *doc, uint32_t start, uint32_t end);
uint32_t            flux_uiadoc_at(UiaDoc const *doc, double x, double y);
bool                flux_uiadoc_lineshown(UiaDoc const *doc, uint32_t line);
void                flux_uiadoc_attr(UiaDoc const *doc, TEXTATTRIBUTEID id, VARIANT *out);
bool                flux_uiadoc_state(FluxUiaContext const *info, XentNodeId node, uint32_t *text, uint32_t *selection);

ITextRangeProvider *
flux_uia_rangenew(FluxUiaContext const *info, XentNodeId node, int sub, uint32_t start, uint32_t end);
SAFEARRAY *flux_uia_rangearray(ITextRangeProvider **ranges, uint32_t count);

#endif

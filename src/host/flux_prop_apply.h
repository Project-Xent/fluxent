#ifndef FLUX_PROP_APPLY_H
#define FLUX_PROP_APPLY_H

#include "controls/state/flux_component_state.h"
#include "store/flux_node_rec.h"
#include "fluxent/flux_node_store.h"

void flux_prop_buttonlabel(FluxStore *store, XentNodeId id, char const *label);

void flux_prop_buttonicon(FluxStore *store, XentNodeId id, char const *icon_name);

void flux_switch_updatemetrics(FluxStore *store, XentNodeId node);

void flux_prop_buttonstyle(FluxStore *store, XentNodeId id, FluxButtonStyle style);

void flux_prop_buttonenabled(FluxStore *store, XentNodeId id, bool enabled);

void flux_prop_checkboxlabel(FluxStore *store, XentNodeId id, char const *label);

void flux_prop_checkboxstate(FluxStore *store, XentNodeId id, FluxCheckState state);

void flux_prop_checkboxenabled(FluxStore *store, XentNodeId id, bool enabled);

void flux_prop_slidervalue(FluxStore *store, XentNodeId id, float value);

void flux_prop_sliderrange(FluxStore *store, XentNodeId id, float min_val, float max_val);

void flux_prop_sliderstep(FluxStore *store, XentNodeId id, float step);

void flux_prop_slidertickfrequency(FluxStore *store, XentNodeId id, float frequency);

void flux_prop_slidertickplacement(FluxStore *store, XentNodeId id, FluxTickPlacement placement);

void flux_prop_slidersnapsto(FluxStore *store, XentNodeId id, FluxSliderSnapsTo snaps_to);

void flux_prop_slidersmallchange(FluxStore *store, XentNodeId id, float small_change);

void flux_prop_sliderlargechange(FluxStore *store, XentNodeId id, float large_change);

void flux_prop_sliderenabled(FluxStore *store, XentNodeId id, bool enabled);

void flux_prop_textcontent(FluxStore *store, XentNodeId id, char const *content);

void flux_prop_textfontsize(FluxStore *store, XentNodeId id, float size);

void flux_prop_textcolor(FluxStore *store, XentNodeId id, FluxColor color);

void flux_prop_textalignment(FluxStore *store, XentNodeId id, FluxTextAlign align);

void flux_prop_textweight(FluxStore *store, XentNodeId id, FluxFontWeight weight);

void flux_prop_textmaxlines(FluxStore *store, XentNodeId id, uint32_t max_lines);

void flux_prop_texttrim(FluxStore *store, XentNodeId id, XentTextTrim trim);

void flux_prop_textwrap(FluxStore *store, XentNodeId id, bool wrap);

void flux_prop_textselectable(FluxStore *store, XentNodeId id, bool selectable);

void flux_prop_textfontfamily(FluxStore *store, XentNodeId id, char const *family);
void flux_prop_textfontstyle(FluxStore *store, XentNodeId id, uint32_t font_style);
void flux_prop_textdecorations(FluxStore *store, XentNodeId id, int32_t decorations);

void flux_prop_fonticonglyph(FluxStore *store, XentNodeId id, char const *glyph);
void flux_prop_fonticonfontfamily(FluxStore *store, XentNodeId id, char const *family);
void flux_prop_fonticonfontsize(FluxStore *store, XentNodeId id, float size);
void flux_prop_fonticonweight(FluxStore *store, XentNodeId id, FluxFontWeight weight);
void flux_prop_fonticoncolor(FluxStore *store, XentNodeId id, FluxColor color);
void flux_prop_fonticonmirrorrtl(FluxStore *store, XentNodeId id, bool mirrored);

void flux_prop_textboxcontent(FluxStore *store, XentNodeId id, char const *content);

void flux_prop_textboxplaceholder(FluxStore *store, XentNodeId id, char const *placeholder);

void flux_prop_textboxenabled(FluxStore *store, XentNodeId id, bool enabled);

void flux_prop_textboxmultiline(FluxStore *store, XentNodeId id, bool multiline);
void flux_prop_textboxwrap(FluxStore *store, XentNodeId id, bool wrap);
void flux_prop_textboxalign(FluxStore *store, XentNodeId id, uint32_t align);
void flux_prop_textboxcasing(FluxStore *store, XentNodeId id, uint32_t casing);
void flux_prop_textboxselstart(FluxStore *store, XentNodeId id, int32_t start);
void flux_prop_textboxsellength(FluxStore *store, XentNodeId id, int32_t length);
void flux_prop_textmaxlength(FluxStore *store, XentNodeId id, int32_t max_length);
void flux_prop_passwordchar(FluxStore *store, XentNodeId id, char const *ch);
void flux_prop_passwordreveal(FluxStore *store, XentNodeId id, uint32_t mode);

void flux_prop_textboxreadonly(FluxStore *store, XentNodeId id, bool readonly);

void flux_prop_progressvalue(FluxStore *store, XentNodeId id, float value);

void flux_prop_progressrange(FluxStore *store, XentNodeId id, float min_val, float max_val);

void flux_prop_progressindeterminate(FluxStore *store, XentNodeId id, bool indeterminate);

void flux_prop_scrolloffset(FluxStore *store, XentNodeId id, float x, float y);

void flux_prop_nodebackground(FluxStore *store, XentNodeId id, FluxColor color);

void flux_prop_nodeborder(FluxStore *store, XentNodeId id, FluxColor color, float width);

void flux_prop_radius(FluxStore *store, XentNodeId id, float radius);

void flux_prop_passwordcontent(FluxStore *store, XentNodeId id, char const *content);

void flux_prop_passwordplaceholder(FluxStore *store, XentNodeId id, char const *placeholder);

void flux_prop_passwordenabled(FluxStore *store, XentNodeId id, bool enabled);

void flux_prop_numberboxvalue(FluxStore *store, XentNodeId id, double value);

void flux_prop_numberboxrange(FluxStore *store, XentNodeId id, double min_val, double max_val);

void flux_prop_numberboxstep(FluxStore *store, XentNodeId id, double step);
void flux_prop_numberboxchanges(FluxStore *store, XentNodeId id, double small_step, double large_step);

void flux_prop_numberboxenabled(FluxStore *store, XentNodeId id, bool enabled);

void flux_prop_numberboxspinenabled(FluxStore *store, XentNodeId id, bool enabled);
void flux_prop_numberboxspin(FluxStore *store, XentNodeId id, uint32_t placement);
void flux_prop_numberboxlarge(FluxStore *store, XentNodeId id, double step);
void flux_prop_numberboxvalidation(FluxStore *store, XentNodeId id, uint32_t mode);
void flux_prop_numberboxwrap(FluxStore *store, XentNodeId id, bool wrap);
void flux_prop_numberboxexpression(FluxStore *store, XentNodeId id, bool accepts);
void flux_prop_numberboxplaceholder(FluxStore *store, XentNodeId id, char const *placeholder);

void flux_prop_hyperlinklabel(FluxStore *store, XentNodeId id, char const *label);

void flux_prop_hyperlinkurl(FluxStore *store, XentNodeId id, char const *url);

void flux_prop_hyperlinkenabled(FluxStore *store, XentNodeId id, bool enabled);

void flux_prop_repeatlabel(FluxStore *store, XentNodeId id, char const *label);

void flux_prop_repeaticon(FluxStore *store, XentNodeId id, char const *icon_name);

void flux_prop_repeatstyle(FluxStore *store, XentNodeId id, FluxButtonStyle style);

void flux_prop_repeatenabled(FluxStore *store, XentNodeId id, bool enabled);

void flux_prop_repeatdelay(FluxStore *store, XentNodeId id, int32_t delay_ms);
void flux_prop_repeatinterval(FluxStore *store, XentNodeId id, int32_t interval_ms);

void flux_prop_progressringvalue(FluxStore *store, XentNodeId id, float value);

void flux_prop_progressringrange(FluxStore *store, XentNodeId id, float min_val, float max_val);

void flux_prop_progressringindeterminate(FluxStore *store, XentNodeId id, bool indeterminate);

void flux_prop_badgemode(FluxStore *store, XentNodeId id, FluxInfoBadgeMode mode);

void flux_prop_badgevalue(FluxStore *store, XentNodeId id, int32_t value);

void flux_prop_comboselected(FluxStore *store, XentNodeId id, int index);
void flux_prop_comboopen(FluxStore *store, XentNodeId id, bool open);
void flux_prop_combomaxdropdown(FluxStore *store, XentNodeId id, float max_h);
void flux_prop_combotextsearch(FluxStore *store, XentNodeId id, bool enabled);
void flux_prop_comboitems(FluxStore *store, XentNodeId id, char const *const *items, int count);

void flux_suggest_setopen(FluxStore *store, XentNodeId asb, bool open);
void flux_suggest_setmaxlist(FluxStore *store, XentNodeId asb, float max_h);
void flux_suggest_setupdatetext(FluxStore *store, XentNodeId asb, bool enabled);

void flux_prop_infobarseverity(FluxStore *store, XentNodeId id, FluxInfoBarSeverity severity);

void flux_prop_infobartitle(FluxStore *store, XentNodeId id, char const *title);

void flux_prop_infobarmessage(FluxStore *store, XentNodeId id, char const *message);

void flux_prop_infobaropen(FluxStore *store, XentNodeId id, bool open);
void flux_prop_infobarclosable(FluxStore *store, XentNodeId id, bool closable);

void flux_prop_expanderexpanded(FluxStore *store, XentNodeId id, XentCtx *ctx, bool expanded);
void flux_prop_expanderheader(FluxStore *store, XentNodeId id, char const *header);
void flux_prop_expanderwidth(FluxStore *store, XentNodeId id, float width);
void flux_prop_expandercontentheight(FluxStore *store, XentNodeId id, float height);
void flux_prop_expanderdirection(FluxStore *store, XentNodeId id, uint32_t direction);

void flux_prop_imagesource(FluxStore *store, XentNodeId id, char const *source);

void flux_prop_imagestretch(FluxStore *store, XentNodeId id, FluxImageStretch stretch);
void flux_prop_imagenine(FluxStore *store, XentNodeId id, XtkPropertyId prop, float value);

void flux_prop_nodetooltip(FluxStore *store, XentNodeId id, char const *text);
void flux_prop_nodedrop(FluxStore *store, XentNodeId id, uint32_t operation);
void flux_prop_nodedragtext(FluxStore *store, XentNodeId id, char const *text);
void flux_prop_nodedragfiles(FluxStore *store, XentNodeId id, char const *paths);

#endif

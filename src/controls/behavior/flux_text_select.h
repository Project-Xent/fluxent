#ifndef FLUX_TEXT_SELECT_H
#define FLUX_TEXT_SELECT_H

#include "controls/state/flux_text_state.h"
#include "store/flux_node_rec.h"

#include <stdbool.h>

void flux_text_selectwire(FluxNodeRec *nd, FluxTextState *td, bool selectable);

#endif

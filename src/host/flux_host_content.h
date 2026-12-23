#ifndef FLUX_HOST_CONTENT_H
#define FLUX_HOST_CONTENT_H

#include <stdbool.h>
#include <xent/xent.h>

typedef struct FluxStore FluxStore;

bool                     flux_host_enablecontent(FluxStore *store, XentNodeId root, bool enabled);

#endif

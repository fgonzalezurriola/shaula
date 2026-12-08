#ifndef SHAULA_PREVIEW_RENDER_H
#define SHAULA_PREVIEW_RENDER_H

#include <glib.h>

#include "preview_state.h"

/* Names the rendered exports in the shared temporary directory. The startup
 * sweep deletes stale files with this prefix, so it must stay Shaula-specific. */
#define SHAULA_PREVIEW_TEMP_PREFIX "shaula-preview-"

char *shaula_render_composited_png_temp(ShaulaPreviewState *state,
                                        GError **error);

#endif

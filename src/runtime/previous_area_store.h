#ifndef SHAULA_RUNTIME_PREVIOUS_AREA_STORE_H
#define SHAULA_RUNTIME_PREVIOUS_AREA_STORE_H

#include "capture_state.h"

#include <glib.h>

/*
 * The persisted format is exactly one decimal line: x|y|width|height\n
 *
 * Stores replace the file atomically, so a concurrent load never sees a partial
 * line. Loads fail closed: a missing or unreadable file, or any content other
 * than four in-range 32-bit fields with nonzero sizes and the final newline,
 * returns FALSE and leaves *out_geometry untouched. The capture command reports
 * that as ERR_PREVIOUS_AREA_UNAVAILABLE.
 */
gboolean shaula_previous_area_store(const char *path,
                                    ShaulaCaptureStateGeometry geometry);

gboolean shaula_previous_area_load(const char *path,
                                   ShaulaCaptureStateGeometry *out_geometry);

#endif

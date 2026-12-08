#ifndef SHAULA_PREVIEW_ANNOTATIONS_INTERNAL_H
#define SHAULA_PREVIEW_ANNOTATIONS_INTERNAL_H

#include "preview_annotations.h"

/* Shared only by the preview_annotations*.c modules. */

/* Measures text with the layout used for drawing, so cached annotation bounds
 * cannot drift from rendered pixels.
 */
ShaulaRect shaula_annotation_text_bounds(ShaulaPoint position, const char *text,
                                         double font_size,
                                         ShaulaTextAlign align,
                                         ShaulaTextFontMode font_mode);
/* Drawing and hit testing must agree on where a headed shaft stops. */
ShaulaPoint shaula_annotation_arrow_shaft_end(ShaulaPoint dir_point,
                                              ShaulaPoint end,
                                              double stroke_width);

#endif

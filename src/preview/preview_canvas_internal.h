#ifndef SHAULA_PREVIEW_CANVAS_INTERNAL_H
#define SHAULA_PREVIEW_CANVAS_INTERNAL_H

#include <gtk/gtk.h>

#include "preview_state.h"

/* Shared only by the preview_canvas*.c modules. */

/* Trail pruning and painting must use the same lifetimes or the tail pops
 * instead of fading out.
 */
#define SHAULA_ERASER_TAIL_RECENT_US 300000
#define SHAULA_ERASER_TAIL_FADE_US 220000

/* preview_canvas_render.c: GtkDrawingAreaDrawFunc; data is the preview state. */
void shaula_preview_canvas_draw(GtkDrawingArea *area, cairo_t *cr, int width,
                                int height, gpointer data);

/* preview_canvas_tools.c: eraser. Trail and segment points are in widget
 * coordinates.
 */
void shaula_preview_canvas_eraser_add_trail_point(ShaulaPreviewState *state,
                                                  double x, double y,
                                                  gint64 now_us);
void shaula_preview_canvas_eraser_start_tail_fade(ShaulaPreviewState *state);
gboolean shaula_preview_canvas_eraser_mark_segment(ShaulaPreviewState *state,
                                                   ShaulaPoint start,
                                                   ShaulaPoint end);

/* preview_canvas_tools.c: document pixel sampling. */
gboolean shaula_preview_canvas_image_point_to_pixel(ShaulaPreviewState *state,
                                                    ShaulaPoint point, int *px,
                                                    int *py);
gboolean shaula_preview_canvas_update_hover_color(ShaulaPreviewState *state,
                                                  double x, double y);
gboolean shaula_preview_canvas_update_hover_color_from_pointer(
    ShaulaPreviewState *state);

/* preview_canvas_tools.c: text drafts. The returned contents are owned by the
 * caller. A positive editing_id re-edits that committed annotation.
 */
char *shaula_preview_canvas_text_view_contents(GtkTextView *view);
void shaula_preview_canvas_begin_text_entry(ShaulaPreviewState *state,
                                            ShaulaPoint image_point,
                                            const char *initial_text,
                                            int editing_id);
void shaula_preview_canvas_begin_text_entry_for_annotation(
    ShaulaPreviewState *state, ShaulaAnnotation *annotation);
gboolean shaula_preview_canvas_begin_text_entry_for_id(
    ShaulaPreviewState *state, int id);

/* preview_canvas_tools.c: commits the current shape draft, if large enough. */
void shaula_preview_canvas_finish_shape_annotation(ShaulaPreviewState *state);

#endif

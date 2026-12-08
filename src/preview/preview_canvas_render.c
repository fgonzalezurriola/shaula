/* Cairo painting for the canvas: backdrop, document, in-progress drafts, and
 * transient overlays. None of this chrome is part of exported images.
 */
#include "preview_canvas.h"
#include "preview_canvas_internal.h"

#include <stdio.h>

#include "preview_measure.h"
#include "preview_spotlight.h"

#define SHAULA_ERASER_PENDING_OPACITY 0.35

static void draw_checker_background(ShaulaPreviewState *state, cairo_t *cr,
                                    int width, int height) {
  if (state->is_dark) {
    cairo_set_source_rgb(cr, 0.11, 0.11, 0.12);
  } else {
    cairo_set_source_rgb(cr, 0.93, 0.93, 0.93);
  }
  cairo_rectangle(cr, 0, 0, width, height);
  cairo_fill(cr);

  int tile = 18;
  for (int y = 0; y < height; y += tile) {
    for (int x = 0; x < width; x += tile) {
      gboolean alt = ((x / tile) + (y / tile)) % 2 == 0;
      if (state->is_dark) {
        cairo_set_source_rgb(cr, alt ? 0.16 : 0.13, alt ? 0.16 : 0.13,
                             alt ? 0.17 : 0.14);
      } else {
        cairo_set_source_rgb(cr, alt ? 0.90 : 0.87, alt ? 0.90 : 0.87,
                             alt ? 0.91 : 0.88);
      }
      cairo_rectangle(cr, x, y, tile, tile);
      cairo_fill(cr);
    }
  }
}

static void draw_annotation_preview(ShaulaPreviewState *state, cairo_t *cr,
                                    ShaulaAnnotation *annotation,
                                    ShaulaAnnotationPreviewFlags flags) {
  if (annotation == NULL)
    return;

  gboolean selected = annotation->selected;
  ShaulaColor color = annotation->color;
  gboolean pending = shaula_preview_is_annotation_pending_erase(state, annotation);
  if (pending) {
    annotation->selected = FALSE;
    annotation->color.a *= SHAULA_ERASER_PENDING_OPACITY;
  }
  shaula_annotation_draw_preview(cr, annotation, flags);
  annotation->selected = selected;
  annotation->color = color;
}

static void draw_image_frame(ShaulaPreviewState *state, cairo_t *cr) {
  int image_w = shaula_preview_image_width(state);
  int image_h = shaula_preview_image_height(state);
  double draw_w = (double)image_w * state->zoom;
  double draw_h = (double)image_h * state->zoom;

  if (state->is_dark) {
    cairo_set_source_rgba(cr, 0, 0, 0, 0.35);
  } else {
    cairo_set_source_rgba(cr, 0, 0, 0, 0.18);
  }
  cairo_rectangle(cr, state->pan_x + 2, state->pan_y + 4, draw_w, draw_h);
  cairo_fill(cr);

  cairo_save(cr);
  cairo_translate(cr, state->pan_x, state->pan_y);
  cairo_scale(cr, state->zoom, state->zoom);
  gdk_cairo_set_source_pixbuf(cr, state->document.image, 0, 0);
  cairo_paint(cr);

  cairo_rectangle(cr, 0, 0, image_w, image_h);
  cairo_clip(cr);
  shaula_preview_draw_spotlight_effect(state, cr);
  guint selected_count = shaula_annotation_editor_selected_count(state);
  ShaulaAnnotationPreviewFlags preview_flags =
      selected_count == 1
          ? SHAULA_ANNOTATION_PREVIEW_SELECTION |
                SHAULA_ANNOTATION_PREVIEW_HANDLES
          : SHAULA_ANNOTATION_PREVIEW_NONE;
  for (guint i = 0; state->document.annotations != NULL &&
                      i < state->document.annotations->len;
       i++) {
    ShaulaAnnotation *annotation =
        g_ptr_array_index(state->document.annotations, i);
    /* Hide the committed text while its string is being re-edited so the draft
     * path is the only visible copy.
     */
    if (state->text_entry != NULL && state->text_editing_id > 0 &&
        annotation != NULL && annotation->id == state->text_editing_id)
      continue;
    draw_annotation_preview(state, cr, annotation, preview_flags);
  }
  if (selected_count > 1) {
    ShaulaRect group_bounds;
    if (shaula_annotation_editor_selected_bounds(state, &group_bounds))
      shaula_annotation_draw_selection_box(cr, group_bounds);
  }
  cairo_restore(cr);

  if (state->is_dark) {
    cairo_set_source_rgba(cr, 1, 1, 1, 0.14);
  } else {
    cairo_set_source_rgba(cr, 0, 0, 0, 0.12);
  }
  cairo_set_line_width(cr, 1);
  cairo_rectangle(cr, state->pan_x + 0.5, state->pan_y + 0.5, draw_w, draw_h);
  cairo_stroke(cr);
}

static void draw_draft_rect(cairo_t *cr, ShaulaRect rect, ShaulaColor color,
                            double stroke_width,
                            PreviewArrowStrokeStyle stroke_style,
                            PreviewRectangleCorners corners, gboolean fill) {
  rect = shaula_rect_normalized(rect);
  if (shaula_rect_is_empty(rect))
    return;
  ShaulaAnnotation *annotation =
      shaula_annotation_new_rectangle(rect, color, stroke_width);
  annotation->data.rectangle.stroke_style = stroke_style;
  annotation->data.rectangle.corners = corners;
  annotation->data.rectangle.filled = fill;
  shaula_annotation_draw(cr, annotation);
  shaula_annotation_free(annotation);
}

static void draw_plain_draft_rect(cairo_t *cr, ShaulaRect rect,
                                  ShaulaColor color, gboolean fill) {
  rect = shaula_rect_normalized(rect);
  if (shaula_rect_is_empty(rect))
    return;
  if (fill) {
    cairo_set_source_rgba(cr, color.r, color.g, color.b, 0.24);
    cairo_rectangle(cr, rect.x, rect.y, rect.width, rect.height);
    cairo_fill_preserve(cr);
  } else {
    cairo_rectangle(cr, rect.x, rect.y, rect.width, rect.height);
  }
  cairo_set_source_rgba(cr, color.r, color.g, color.b, 0.95);
  cairo_set_line_width(cr, 2.0);
  cairo_stroke(cr);
}

static void draw_arrow_draft(cairo_t *cr, ShaulaPreviewState *state) {
  ShaulaAnnotation *annotation = shaula_annotation_new_arrow(
      state->drag_start_image, state->drag_current_image,
      state->tool_defaults.arrow_line.color,
      state->tool_defaults.arrow_line.stroke_width);
  annotation->data.arrow.has_head =
      state->operation != SHAULA_OPERATION_LINE;
  annotation->data.arrow.stroke_style =
      state->tool_defaults.arrow_line.stroke_style;
  shaula_annotation_draw(cr, annotation);
  shaula_annotation_free(annotation);
}

static void draw_measure_draft(cairo_t *cr, ShaulaPreviewState *state) {
  ShaulaAnnotation *annotation = shaula_annotation_new_measure(
      state->drag_start_image, state->drag_current_image,
      state->tool_defaults.measure.color,
      state->tool_defaults.measure.stroke_width);
  shaula_annotation_draw(cr, annotation);
  shaula_annotation_free(annotation);
}

static int text_view_cursor_byte_index(GtkTextView *view, const char *text) {
  GtkTextBuffer *buffer = gtk_text_view_get_buffer(view);
  GtkTextMark *insert = gtk_text_buffer_get_insert(buffer);
  GtkTextIter iter;
  gtk_text_buffer_get_iter_at_mark(buffer, &iter, insert);
  int char_offset = gtk_text_iter_get_offset(&iter);
  const char *cursor = g_utf8_offset_to_pointer(text != NULL ? text : "",
                                                char_offset);
  return (int)(cursor - (text != NULL ? text : ""));
}

static void draw_text_insertion_caret(cairo_t *cr, ShaulaPreviewState *state,
                                      ShaulaRect caret) {
  double zoom = MAX(state->zoom, 0.01);
  double line_width = MAX(1.25 / zoom, 0.8);
  double height = MAX(caret.height, state->tool_defaults.text.font_size * 1.1);
  double x = caret.x;
  double y0 = caret.y;
  double y1 = y0 + height;

  cairo_save(cr);
  cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
  cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.55);
  cairo_set_line_width(cr, line_width + 2.0 / zoom);
  cairo_move_to(cr, x, y0);
  cairo_line_to(cr, x, y1);
  cairo_stroke(cr);

  cairo_set_source_rgba(cr, state->tool_defaults.text.color.r,
                        state->tool_defaults.text.color.g,
                        state->tool_defaults.text.color.b,
                        state->tool_defaults.text.color.a);
  cairo_set_line_width(cr, line_width);
  cairo_move_to(cr, x, y0);
  cairo_line_to(cr, x, y1);
  cairo_stroke(cr);
  cairo_restore(cr);
}

static void draw_text_draft(cairo_t *cr, ShaulaPreviewState *state) {
  if (state->text_entry == NULL)
    return;

  char *text = shaula_preview_canvas_text_view_contents(
      GTK_TEXT_VIEW(state->text_entry));
  int cursor_byte_index =
      text_view_cursor_byte_index(GTK_TEXT_VIEW(state->text_entry), text);
  ShaulaAnnotation *annotation = shaula_annotation_new_text(
      state->text_anchor_image, text, state->tool_defaults.text.color,
      state->tool_defaults.text.font_size, state->tool_defaults.text.align,
      state->tool_defaults.text.font_mode);
  shaula_annotation_draw(cr, annotation);
  ShaulaRect caret = {0};
  gboolean has_caret =
      shaula_annotation_text_cursor_rect(annotation, cursor_byte_index, &caret);
  if (has_caret)
    draw_text_insertion_caret(cr, state, caret);
  shaula_annotation_free(annotation);
  g_free(text);
}

static void draw_path_draft(cairo_t *cr, ShaulaPreviewState *state,
                            ShaulaColor color, double stroke_width) {
  if (state->draft_pen_points == NULL || state->draft_pen_points->len < 2)
    return;
  ShaulaPoint *points = (ShaulaPoint *)state->draft_pen_points->data;
  cairo_save(cr);
  cairo_set_source_rgba(cr, color.r, color.g, color.b, color.a);
  cairo_set_line_width(cr, stroke_width);
  cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
  cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
  cairo_move_to(cr, points[0].x, points[0].y);
  for (guint i = 1; i < state->draft_pen_points->len; i++)
    cairo_line_to(cr, points[i].x, points[i].y);
  cairo_stroke(cr);
  cairo_restore(cr);
}

static void draw_crop_overlay(cairo_t *cr, ShaulaPreviewState *state) {
  if (!state->has_crop_draft)
    return;
  int image_w = shaula_preview_image_width(state);
  int image_h = shaula_preview_image_height(state);
  ShaulaRect rect = shaula_rect_clamped_c(state->crop_draft, image_w, image_h);

  cairo_save(cr);
  cairo_rectangle(cr, 0, 0, image_w, image_h);
  cairo_rectangle(cr, rect.x, rect.y, rect.width, rect.height);
  cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
  cairo_set_source_rgba(cr, 0, 0, 0, 0.45);
  cairo_fill(cr);
  cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
  cairo_set_source_rgba(cr, 1, 1, 1, 0.92);
  cairo_set_line_width(cr, 1.0);
  cairo_rectangle(cr, rect.x + 0.5, rect.y + 0.5, rect.width, rect.height);
  cairo_stroke(cr);
  cairo_restore(cr);
}

static void draw_region_selection(cairo_t *cr, ShaulaPreviewState *state) {
  if (state->properties_hud.active_panel == SHAULA_PROPERTIES_PANEL_SPOTLIGHT)
    return;
  if (!state->has_region_selection &&
      state->operation != SHAULA_OPERATION_SELECT_REGION)
    return;

  ShaulaRect rect = state->operation == SHAULA_OPERATION_SELECT_REGION
                        ? shaula_rect_from_points(state->drag_start_image,
                                                  state->drag_current_image)
                        : state->region_selection_rect;
  rect = shaula_rect_clamped_c(rect, shaula_preview_image_width(state),
                               shaula_preview_image_height(state));
  if (shaula_rect_is_empty(rect))
    return;

  cairo_save(cr);
  cairo_set_source_rgba(cr, 0.04, 0.05, 0.06, 0.16);
  cairo_rectangle(cr, 0, 0, shaula_preview_image_width(state),
                  shaula_preview_image_height(state));
  cairo_rectangle(cr, rect.x, rect.y, rect.width, rect.height);
  cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
  cairo_fill(cr);
  cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);

  cairo_set_source_rgba(cr, 0.92, 0.94, 0.96, 0.96);
  cairo_set_line_width(cr, 1.5);
  double dashes[] = {6.0, 4.0};
  cairo_set_dash(cr, dashes, 2, 0);
  cairo_rectangle(cr, rect.x + 0.5, rect.y + 0.5, rect.width, rect.height);
  cairo_stroke(cr);

  cairo_set_dash(cr, NULL, 0, 0);
  cairo_set_source_rgba(cr, 0.08, 0.09, 0.10, 0.55);
  cairo_set_line_width(cr, 3.0);
  cairo_rectangle(cr, rect.x, rect.y, rect.width, rect.height);
  cairo_stroke(cr);
  cairo_restore(cr);
}

static void draw_live_measure(cairo_t *cr, ShaulaPreviewState *state) {
  if (!state->measure_has_live)
    return;
  ShaulaMeasureResult *r = &state->measure_result;
  double x0 = (double)r->left;
  double y0 = (double)r->top;
  double x1 = (double)r->right + 1.0;
  double y1 = (double)r->bottom + 1.0;

  cairo_save(cr);
  cairo_set_source_rgba(cr, state->tool_defaults.measure.color.r,
                        state->tool_defaults.measure.color.g,
                        state->tool_defaults.measure.color.b, 0.85);
  cairo_set_line_width(
      cr, state->tool_defaults.measure.stroke_width / state->zoom);

  if (r->width > 1 && r->height > 1) {
    cairo_rectangle(cr, x0, y0, x1 - x0, y1 - y0);
    cairo_stroke(cr);
  } else if (r->width > 1) {
    cairo_move_to(cr, x0, y0);
    cairo_line_to(cr, x1, y0);
    cairo_stroke(cr);
  } else if (r->height > 1) {
    cairo_move_to(cr, x0, y0);
    cairo_line_to(cr, x0, y1);
    cairo_stroke(cr);
  }

  double foot = 6.0 / state->zoom;
  cairo_set_line_width(
      cr, state->tool_defaults.measure.stroke_width / state->zoom);
  if (r->width > 1) {
    cairo_move_to(cr, x0, y0 - foot);
    cairo_line_to(cr, x0, y0 + foot);
    cairo_stroke(cr);
    cairo_move_to(cr, x1, y0 - foot);
    cairo_line_to(cr, x1, y0 + foot);
    cairo_stroke(cr);
  }
  if (r->height > 1) {
    cairo_move_to(cr, x0 - foot, y0);
    cairo_line_to(cr, x0 + foot, y0);
    cairo_stroke(cr);
    cairo_move_to(cr, x0 - foot, y1);
    cairo_line_to(cr, x0 + foot, y1);
    cairo_stroke(cr);
  }

  char label[128];
  if (r->width > 1 && r->height > 1)
    snprintf(label, sizeof(label), "%d \xc3\x97 %d px", r->width, r->height);
  else if (r->width > 1)
    snprintf(label, sizeof(label), "%d px", r->width);
  else if (r->height > 1)
    snprintf(label, sizeof(label), "%d px", r->height);
  else
    snprintf(label, sizeof(label), "1 px");

  double lx = (x0 + x1) / 2.0;
  double ly = (y0 + y1) / 2.0 - 8.0 / state->zoom;
  cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL,
                         CAIRO_FONT_WEIGHT_BOLD);
  cairo_set_font_size(cr, 13.0 / state->zoom);
  cairo_text_extents_t extents;
  cairo_text_extents(cr, label, &extents);
  cairo_set_source_rgba(cr, 0.0, 0.1, 0.2, 0.82);
  cairo_rectangle(cr, lx - extents.width / 2.0 - 5.0 / state->zoom,
                  ly - extents.height - 5.0 / state->zoom,
                  extents.width + 10.0 / state->zoom,
                  extents.height + 8.0 / state->zoom);
  cairo_fill(cr);
  cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
  cairo_move_to(cr, lx - extents.width / 2.0, ly - 4.0 / state->zoom);
  cairo_show_text(cr, label);

  cairo_restore(cr);
}

static void draw_drafts(ShaulaPreviewState *state, cairo_t *cr) {
  cairo_save(cr);
  cairo_translate(cr, state->pan_x, state->pan_y);
  cairo_scale(cr, state->zoom, state->zoom);
  cairo_rectangle(cr, 0, 0, shaula_preview_image_width(state),
                  shaula_preview_image_height(state));
  cairo_clip(cr);

  draw_live_measure(cr, state);

  switch (state->operation) {
  case SHAULA_OPERATION_ARROW:
  case SHAULA_OPERATION_LINE:
    draw_arrow_draft(cr, state);
    break;
  case SHAULA_OPERATION_RECTANGLE:
    draw_draft_rect(cr,
                    shaula_rect_from_points(state->drag_start_image,
                                            state->drag_current_image),
                    state->tool_defaults.rectangle.color,
                    state->tool_defaults.rectangle.stroke_width,
                    state->tool_defaults.rectangle.stroke_style,
                    state->tool_defaults.rectangle.corners,
                    state->tool_defaults.rectangle.filled);
    break;
  case SHAULA_OPERATION_HIGHLIGHT:
    draw_path_draft(cr, state, state->tool_defaults.highlight.color,
                    state->tool_defaults.highlight.stroke_width);
    break;
  case SHAULA_OPERATION_MEASURE:
    draw_measure_draft(cr, state);
    break;
  case SHAULA_OPERATION_PEN:
    draw_path_draft(cr, state, state->tool_defaults.pen.color,
                    state->tool_defaults.pen.stroke_width);
    break;
  case SHAULA_OPERATION_TEXT:
    draw_text_draft(cr, state);
    break;
  case SHAULA_OPERATION_SPOTLIGHT:
    draw_plain_draft_rect(cr,
                          shaula_rect_from_points(state->drag_start_image,
                                                  state->drag_current_image),
                          state->tool_defaults.spotlight.border_color, FALSE);
    break;
  case SHAULA_OPERATION_CROP:
  case SHAULA_OPERATION_ERASE_ANNOTATIONS:
  case SHAULA_OPERATION_NONE:
  case SHAULA_OPERATION_PAN:
  case SHAULA_OPERATION_MOVE:
  case SHAULA_OPERATION_BEND_ARROW:
  case SHAULA_OPERATION_RESIZE_ANNOTATION:
  case SHAULA_OPERATION_SELECT_REGION:
    break;
  }
  draw_region_selection(cr, state);
  draw_crop_overlay(cr, state);
  cairo_restore(cr);
}

static void draw_eraser_overlay(ShaulaPreviewState *state, cairo_t *cr) {
  if (state == NULL || state->area == NULL ||
      (state->active_tool != SHAULA_TOOL_ERASER &&
       !state->eraser_tail_fading))
    return;

  GdkRGBA fg;
  gtk_style_context_get_color(gtk_widget_get_style_context(state->area), &fg);
  gint64 now = g_get_monotonic_time();
  double fade = 1.0;
  if (state->eraser_tail_fading) {
    fade = 1.0 - (double)(now - state->eraser_tail_fade_start_us) /
                     (double)SHAULA_ERASER_TAIL_FADE_US;
    fade = CLAMP(fade, 0.0, 1.0);
  }

  if (state->eraser_trail != NULL && state->eraser_trail->len > 1) {
    double radius = state->tool_defaults.eraser.size;
    cairo_save(cr);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.055 * fade);
    cairo_set_line_width(cr, radius * 0.95);
    ShaulaEraserTrailPoint first =
        g_array_index(state->eraser_trail, ShaulaEraserTrailPoint, 0);
    cairo_move_to(cr, first.x, first.y);
    for (guint i = 1; i < state->eraser_trail->len; i++) {
      ShaulaEraserTrailPoint point =
          g_array_index(state->eraser_trail, ShaulaEraserTrailPoint, i);
      cairo_line_to(cr, point.x, point.y);
    }
    cairo_stroke(cr);

    cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);
    for (guint i = 1; i < state->eraser_trail->len; i++) {
      ShaulaEraserTrailPoint a =
          g_array_index(state->eraser_trail, ShaulaEraserTrailPoint, i - 1);
      ShaulaEraserTrailPoint b =
          g_array_index(state->eraser_trail, ShaulaEraserTrailPoint, i);
      double age =
          (double)(now - b.time_us) / (double)SHAULA_ERASER_TAIL_RECENT_US;
      double freshness = 1.0 - CLAMP(age, 0.0, 1.0);
      double alpha = state->eraser_tail_fading ? freshness * fade : freshness;
      if (alpha <= 0.02)
        continue;
      double width = 2.0 + radius * 0.72 * alpha;
      cairo_set_line_width(cr, width);
      cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.16 * alpha);
      cairo_move_to(cr, a.x, a.y);
      cairo_line_to(cr, b.x, b.y);
      cairo_stroke(cr);
    }
    cairo_restore(cr);
  }

  if (state->active_tool == SHAULA_TOOL_ERASER && state->eraser_hover_valid) {
    double radius = state->tool_defaults.eraser.size;
    cairo_save(cr);
    cairo_set_line_width(cr, 1.5);
    cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.88);
    cairo_arc(cr, state->eraser_hover_screen.x, state->eraser_hover_screen.y,
              radius, 0, 2.0 * G_PI);
    cairo_stroke(cr);
    cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.10);
    cairo_arc(cr, state->eraser_hover_screen.x, state->eraser_hover_screen.y,
              radius, 0, 2.0 * G_PI);
    cairo_fill(cr);
    cairo_restore(cr);
  }
}

void shaula_preview_canvas_draw(GtkDrawingArea *area, cairo_t *cr, int width,
                                int height, gpointer data) {
  (void)area;
  ShaulaPreviewState *state = data;
  shaula_preview_update_theme_state(state);
  shaula_preview_update_fit_zoom(state);

  draw_checker_background(state, cr, width, height);
  if (state->document.image == NULL)
    return;
  draw_image_frame(state, cr);
  draw_drafts(state, cr);
  draw_eraser_overlay(state, cr);
}

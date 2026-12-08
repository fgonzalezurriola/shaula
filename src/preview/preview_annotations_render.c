/* Cairo/Pango output for annotations. Text layout stays next to drawing so
 * cached bounds, the draft caret, and exported pixels share one set of metrics.
 */
#include "preview_annotations.h"
#include "preview_annotations_internal.h"

#include <gdk/gdk.h>
#include <math.h>
#include <pango/pangocairo.h>
#include <stdio.h>
#include <string.h>

const char *shaula_text_font_family(ShaulaTextFontMode font_mode) {
  switch (font_mode) {
  case SHAULA_TEXT_FONT_SKETCH:
    return "Excalifont, Virgil, Comic Shanns, Sans";
  case SHAULA_TEXT_FONT_NORMAL:
  default:
    return "Geist, Inter, Sans";
  }
}

static PangoLayout *create_text_layout(cairo_t *cr, const char *text,
                                       double font_size,
                                       ShaulaTextFontMode font_mode,
                                       PangoFontDescription **desc_out) {
  PangoLayout *layout = pango_cairo_create_layout(cr);
  pango_layout_set_text(layout, text != NULL ? text : "", -1);
  PangoFontDescription *desc =
      pango_font_description_from_string(shaula_text_font_family(font_mode));
  gboolean sketch = font_mode == SHAULA_TEXT_FONT_SKETCH;
  pango_font_description_set_weight(desc, sketch ? PANGO_WEIGHT_NORMAL
                                                 : PANGO_WEIGHT_BOLD);
  pango_font_description_set_absolute_size(
      desc,
      font_size * PANGO_SCALE * (sketch ? 1.4 : 1.3)); /* Pango compensation */
  pango_layout_set_font_description(layout, desc);
  if (desc_out != NULL)
    *desc_out = desc;
  else
    pango_font_description_free(desc);
  return layout;
}

static double text_line_advance(PangoRectangle logical, double font_size) {
  return MAX(font_size * 1.25, (double)logical.height);
}

typedef struct {
  PangoRectangle ink;
  PangoRectangle logical;
  ShaulaRect bounds;
  double draw_x;
  double draw_y;
  double advance;
} ShaulaTextLineMetrics;

static ShaulaTextLineMetrics
text_line_metrics(PangoLayout *layout, const char *line, int line_len,
                  ShaulaPoint position, double y, double font_size,
                  ShaulaTextAlign align) {
  pango_layout_set_text(layout, line != NULL ? line : "", line_len);
  ShaulaTextLineMetrics metrics = {0};
  pango_layout_get_pixel_extents(layout, &metrics.ink, &metrics.logical);

  metrics.draw_x = position.x;
  if (align == SHAULA_TEXT_ALIGN_CENTER)
    metrics.draw_x -= (double)metrics.logical.width * 0.5;
  else if (align == SHAULA_TEXT_ALIGN_RIGHT)
    metrics.draw_x -= (double)metrics.logical.width;
  metrics.draw_y = y;

  double x0 = MIN((double)metrics.ink.x, (double)metrics.logical.x);
  double y0 = MIN((double)metrics.ink.y, (double)metrics.logical.y);
  double x1 = MAX((double)metrics.ink.x + (double)metrics.ink.width,
                  (double)metrics.logical.x + (double)metrics.logical.width);
  double y1 = MAX((double)metrics.ink.y + (double)metrics.ink.height,
                  (double)metrics.logical.y + (double)metrics.logical.height);
  metrics.bounds =
      (ShaulaRect){metrics.draw_x + x0, metrics.draw_y + y0,
                   MAX(0.0, x1 - x0), MAX(0.0, y1 - y0)};
  metrics.advance = text_line_advance(metrics.logical, font_size);
  return metrics;
}

ShaulaRect shaula_annotation_text_bounds(ShaulaPoint position, const char *text,
                                         double font_size,
                                         ShaulaTextAlign align,
                                         ShaulaTextFontMode font_mode) {
  cairo_surface_t *surface =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
  cairo_t *cr = cairo_create(surface);
  PangoFontDescription *desc = NULL;
  PangoLayout *layout =
      create_text_layout(cr, "", font_size, font_mode, &desc);
  char **lines = g_strsplit(text != NULL ? text : "", "\n", -1);
  double min_x = position.x;
  double max_x = position.x;
  double y = position.y;
  double max_y = position.y;
  for (int i = 0; lines[i] != NULL; i++) {
    ShaulaTextLineMetrics metrics =
        text_line_metrics(layout, lines[i], -1, position, y, font_size, align);
    min_x = MIN(min_x, metrics.bounds.x);
    max_x = MAX(max_x, metrics.bounds.x + metrics.bounds.width);
    max_y = MAX(max_y, metrics.bounds.y + metrics.bounds.height);
    y += metrics.advance;
  }
  if (lines[0] == NULL)
    max_y = MAX(max_y, position.y + font_size * 1.25);
  g_strfreev(lines);
  pango_font_description_free(desc);
  g_object_unref(layout);
  cairo_destroy(cr);
  cairo_surface_destroy(surface);

  return (ShaulaRect){min_x, position.y, max_x - min_x,
                      MAX(font_size * 1.25, max_y - position.y)};
}

gboolean shaula_annotation_text_cursor_rect(const ShaulaAnnotation *annotation,
                                            int cursor_byte_index,
                                            ShaulaRect *rect) {
  if (annotation == NULL || annotation->type != SHAULA_ANNOTATION_TEXT ||
      rect == NULL)
    return FALSE;

  const char *text = annotation->data.text.text != NULL
                         ? annotation->data.text.text
                         : "";
  int text_len = (int)strlen(text);
  cursor_byte_index = CLAMP(cursor_byte_index, 0, text_len);

  cairo_surface_t *surface =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
  cairo_t *cr = cairo_create(surface);
  PangoFontDescription *desc = NULL;
  PangoLayout *layout =
      create_text_layout(cr, "", annotation->data.text.font_size,
                         annotation->data.text.font_mode, &desc);

  const char *line_start = text;
  int line_start_byte = 0;
  double y = annotation->data.text.position.y;
  gboolean found = FALSE;
  while (TRUE) {
    const char *line_end = strchr(line_start, '\n');
    if (line_end == NULL)
      line_end = text + text_len;
    int line_len = (int)(line_end - line_start);
    int line_end_byte = line_start_byte + line_len;

    ShaulaTextLineMetrics metrics =
        text_line_metrics(layout, line_start, line_len,
                          annotation->data.text.position, y,
                          annotation->data.text.font_size,
                          annotation->data.text.align);
    if (cursor_byte_index <= line_end_byte) {
      int line_cursor_byte =
          CLAMP(cursor_byte_index - line_start_byte, 0, line_len);
      PangoRectangle strong = {0};
      pango_layout_get_cursor_pos(layout, line_cursor_byte, &strong, NULL);
      double cursor_x =
          metrics.draw_x + (double)strong.x / (double)PANGO_SCALE;
      double cursor_y =
          metrics.draw_y + (double)strong.y / (double)PANGO_SCALE;
      double height = (double)strong.height / (double)PANGO_SCALE;
      if (height <= 0.0)
        height = metrics.advance;
      *rect = (ShaulaRect){cursor_x, cursor_y, 0.0, height};
      found = TRUE;
      break;
    }

    y += metrics.advance;
    if (*line_end != '\n')
      break;
    line_start = line_end + 1;
    line_start_byte = line_end_byte + 1;
  }

  pango_font_description_free(desc);
  g_object_unref(layout);
  cairo_destroy(cr);
  cairo_surface_destroy(surface);
  return found;
}

static void set_annotation_color(cairo_t *cr, ShaulaColor color, double alpha) {
  cairo_set_source_rgba(cr, color.r, color.g, color.b, color.a * alpha);
}

static double screen_px_to_user(cairo_t *cr, double px) {
  double dx = px;
  double dy = 0.0;
  cairo_device_to_user_distance(cr, &dx, &dy);
  return fabs(dx);
}

static void rectangle_path(cairo_t *cr, ShaulaRect rect,
                           PreviewRectangleCorners corners) {
  rect = shaula_rect_normalized(rect);
  if (corners == PREVIEW_RECTANGLE_CORNERS_SQUARE) {
    cairo_rectangle(cr, rect.x, rect.y, rect.width, rect.height);
    return;
  }

  double radius = MIN(12.0, MIN(rect.width, rect.height) * 0.16);
  if (radius <= 0.5) {
    cairo_rectangle(cr, rect.x, rect.y, rect.width, rect.height);
    return;
  }

  double x = rect.x;
  double y = rect.y;
  double w = rect.width;
  double h = rect.height;
  cairo_new_sub_path(cr);
  cairo_arc(cr, x + w - radius, y + radius, radius, -0.5 * G_PI, 0);
  cairo_arc(cr, x + w - radius, y + h - radius, radius, 0, 0.5 * G_PI);
  cairo_arc(cr, x + radius, y + h - radius, radius, 0.5 * G_PI, G_PI);
  cairo_arc(cr, x + radius, y + radius, radius, G_PI, 1.5 * G_PI);
  cairo_close_path(cr);
}

void shaula_annotation_draw_selection_box(cairo_t *cr, ShaulaRect bounds) {
  bounds = shaula_rect_normalized(bounds);
  cairo_save(cr);
  cairo_set_source_rgba(cr, 0.10, 0.11, 0.12, 0.68);
  cairo_set_line_width(cr, 3.0);
  cairo_rectangle(cr, bounds.x - 3.0, bounds.y - 3.0, bounds.width + 6.0,
                  bounds.height + 6.0);
  cairo_stroke(cr);

  cairo_set_source_rgba(cr, 0.92, 0.94, 0.96, 0.98);
  cairo_set_line_width(cr, 1.5);
  double dashes[] = {4.0, 3.0};
  cairo_set_dash(cr, dashes, 2, 0);
  cairo_rectangle(cr, bounds.x - 2.0, bounds.y - 2.0, bounds.width + 4.0,
                  bounds.height + 4.0);
  cairo_stroke(cr);
  cairo_restore(cr);
}

static void draw_square_handle(cairo_t *cr, ShaulaPoint point) {
  double px = screen_px_to_user(cr, 1.0);
  double size = 7.0 * px;
  cairo_save(cr);
  cairo_rectangle(cr, point.x - size / 2.0, point.y - size / 2.0, size, size);
  cairo_set_source_rgba(cr, 0.98, 0.98, 0.98, 0.92);
  cairo_fill_preserve(cr);
  cairo_set_source_rgba(cr, 0.08, 0.09, 0.10, 0.82);
  cairo_set_line_width(cr, MAX(1.25 * px, 0.6));
  cairo_stroke(cr);
  cairo_restore(cr);
}

static void draw_round_handle(cairo_t *cr, ShaulaPoint point) {
  double px = screen_px_to_user(cr, 1.0);
  cairo_save(cr);
  cairo_arc(cr, point.x, point.y, 4.5 * px, 0, 2 * G_PI);
  cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 1.0);
  cairo_fill_preserve(cr);
  cairo_set_source_rgba(cr, 0.08, 0.09, 0.10, 0.9);
  cairo_set_line_width(cr, MAX(1.5 * px, 0.6));
  cairo_stroke(cr);
  cairo_restore(cr);
}

static void draw_corner_handles(cairo_t *cr, ShaulaRect rect) {
  rect = shaula_rect_normalized(rect);
  double x0 = rect.x;
  double y0 = rect.y;
  double x1 = rect.x + rect.width;
  double y1 = rect.y + rect.height;
  draw_square_handle(cr, (ShaulaPoint){x0, y0});
  draw_square_handle(cr, (ShaulaPoint){x1, y0});
  draw_square_handle(cr, (ShaulaPoint){x1, y1});
  draw_square_handle(cr, (ShaulaPoint){x0, y1});
}

static void draw_rectangle_handles(cairo_t *cr, ShaulaRect rect) {
  rect = shaula_rect_normalized(rect);
  double x0 = rect.x;
  double y0 = rect.y;
  double x1 = rect.x + rect.width;
  double y1 = rect.y + rect.height;
  double cx = rect.x + rect.width / 2.0;
  double cy = rect.y + rect.height / 2.0;
  draw_corner_handles(cr, rect);
  draw_square_handle(cr, (ShaulaPoint){cx, y0});
  draw_square_handle(cr, (ShaulaPoint){x1, cy});
  draw_square_handle(cr, (ShaulaPoint){cx, y1});
  draw_square_handle(cr, (ShaulaPoint){x0, cy});
}

static void draw_rectangle_selection(cairo_t *cr, ShaulaRect rect) {
  rect = shaula_rect_normalized(rect);
  if (shaula_rect_is_empty(rect))
    return;

  double px = screen_px_to_user(cr, 1.0);
  double pad = MAX(3.0 * px, 1.0);
  cairo_save(cr);
  cairo_set_source_rgba(cr, 0.08, 0.09, 0.10, 0.58);
  cairo_set_line_width(cr, MAX(3.0 * px, 1.0));
  rectangle_path(cr,
                 (ShaulaRect){rect.x - pad, rect.y - pad,
                              rect.width + 2.0 * pad,
                              rect.height + 2.0 * pad},
                 PREVIEW_RECTANGLE_CORNERS_SQUARE);
  cairo_stroke(cr);

  cairo_set_source_rgba(cr, 0.92, 0.94, 0.96, 0.96);
  cairo_set_line_width(cr, MAX(1.5 * px, 0.75));
  double dashes[] = {4.0 * px, 3.0 * px};
  cairo_set_dash(cr, dashes, 2, 0);
  rectangle_path(cr,
                 (ShaulaRect){rect.x - pad, rect.y - pad,
                              rect.width + 2.0 * pad,
                              rect.height + 2.0 * pad},
                 PREVIEW_RECTANGLE_CORNERS_SQUARE);
  cairo_stroke(cr);
  cairo_restore(cr);
}

static void draw_pen_path(cairo_t *cr, ShaulaPenPath path) {
  if (path.len <= 0)
    return;
  cairo_move_to(cr, path.points[0].x, path.points[0].y);
  for (int i = 1; i < path.len; i++)
    cairo_line_to(cr, path.points[i].x, path.points[i].y);
  cairo_stroke(cr);
}

/* Draws a filled triangular arrowhead that scales with stroke width. The
 * head size is proportional to the shaft width so thicker arrows get larger
 * heads, matching Shottr-like proportions.
 */
static void draw_filled_arrow_head(cairo_t *cr, ShaulaPoint dir_point,
                                   ShaulaPoint end, double stroke_width) {
  double head_len = MAX(12.0, stroke_width * 4.5);
  double head_half = MAX(5.0, stroke_width * 2.0);
  double angle = atan2(end.y - dir_point.y, end.x - dir_point.x);
  double a1 = angle + G_PI - 0.42;
  double a2 = angle + G_PI + 0.42;
  double bx = end.x + cos(angle + G_PI) * head_len;
  double by = end.y + sin(angle + G_PI) * head_len;
  (void)bx;
  (void)by;
  cairo_move_to(cr, end.x, end.y);
  cairo_line_to(cr, end.x + cos(a1) * head_len, end.y + sin(a1) * head_len);
  cairo_line_to(cr, end.x + cos(angle + G_PI) * head_len * 0.65,
                end.y + sin(angle + G_PI) * head_len * 0.65);
  cairo_line_to(cr, end.x + cos(a2) * head_len, end.y + sin(a2) * head_len);
  cairo_close_path(cr);
  cairo_fill(cr);
  (void)head_half;
}

static void apply_arrow_stroke_style(cairo_t *cr, PreviewArrowStrokeStyle style,
                                     double stroke_width) {
  switch (style) {
  case PREVIEW_ARROW_STROKE_SOLID:
    cairo_set_dash(cr, NULL, 0, 0);
    break;
  case PREVIEW_ARROW_STROKE_DASHED: {
    double dashes[] = {stroke_width * 4.0, stroke_width * 2.4};
    cairo_set_dash(cr, dashes, 2, 0);
    break;
  }
  case PREVIEW_ARROW_STROKE_DOTTED: {
    double dots[] = {0.1, stroke_width * 2.2};
    cairo_set_dash(cr, dots, 2, 0);
    break;
  }
  }
}

static void draw_arrow_shape(cairo_t *cr, const ShaulaAnnotation *annotation) {
  ShaulaPoint start = annotation->data.arrow.start;
  ShaulaPoint end = annotation->data.arrow.end;
  ShaulaPoint control =
      annotation->data.arrow.is_curved ? annotation->data.arrow.control : start;
  ShaulaPoint dir_point = annotation->data.arrow.is_curved ? control : start;
  apply_arrow_stroke_style(cr, annotation->data.arrow.stroke_style,
                           annotation->stroke_width);

  if (annotation->data.arrow.is_curved) {
    double shorten = annotation->data.arrow.has_head
                         ? MAX(12.0, annotation->stroke_width * 4.5) * 0.55
                         : 0.0;
    double dist12 = shaula_point_distance(control, end);
    double t_end = 1.0;
    if (dist12 > 0.001) {
      double delta_t = shorten / (2.0 * dist12);
      if (delta_t < 1.0)
        t_end = 1.0 - delta_t;
      else
        t_end = 0.0;
    }
    ShaulaPoint q0 = start;
    ShaulaPoint q1 = {(1 - t_end) * start.x + t_end * control.x,
                      (1 - t_end) * start.y + t_end * control.y};
    ShaulaPoint q2 = {
        (1 - t_end) * q1.x + t_end * ((1 - t_end) * control.x + t_end * end.x),
        (1 - t_end) * q1.y + t_end * ((1 - t_end) * control.y + t_end * end.y)};

    cairo_move_to(cr, q0.x, q0.y);
    cairo_curve_to(cr, q0.x + (q1.x - q0.x) * 2.0 / 3.0,
                   q0.y + (q1.y - q0.y) * 2.0 / 3.0,
                   q2.x + (q1.x - q2.x) * 2.0 / 3.0,
                   q2.y + (q1.y - q2.y) * 2.0 / 3.0, q2.x, q2.y);
    cairo_stroke(cr);
    dir_point = q1;
  } else {
    ShaulaPoint shaft_end_pt =
        annotation->data.arrow.has_head
            ? shaula_annotation_arrow_shaft_end(dir_point, end,
                                                annotation->stroke_width)
            : end;
    cairo_move_to(cr, start.x, start.y);
    cairo_line_to(cr, shaft_end_pt.x, shaft_end_pt.y);
    cairo_stroke(cr);
  }

  cairo_set_dash(cr, NULL, 0, 0);
  if (annotation->data.arrow.has_head)
    draw_filled_arrow_head(cr, dir_point, end, annotation->stroke_width);
}

static void draw_measure_label(cairo_t *cr,
                               const ShaulaAnnotation *annotation) {
  char label[64];
  if (annotation->data.measure.rect_width > 0 &&
      annotation->data.measure.rect_height > 0) {
    snprintf(label, sizeof(label), "%d \xc3\x97 %d px",
             annotation->data.measure.rect_width,
             annotation->data.measure.rect_height);
  } else {
    snprintf(label, sizeof(label), "%.0f px",
             annotation->data.measure.distance_px);
  }
  ShaulaPoint start = annotation->data.measure.start;
  ShaulaPoint end = annotation->data.measure.end;
  double x = (start.x + end.x) / 2.0;
  double y = (start.y + end.y) / 2.0 - 8.0;

  cairo_save(cr);
  cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL,
                         CAIRO_FONT_WEIGHT_BOLD);
  cairo_set_font_size(cr, 13.0);
  cairo_text_extents_t extents;
  cairo_text_extents(cr, label, &extents);
  cairo_move_to(cr, x - extents.width / 2.0, y - 4.0);
  cairo_show_text(cr, label);
  cairo_restore(cr);
}

void shaula_annotation_draw_preview(cairo_t *cr,
                                    const ShaulaAnnotation *annotation,
                                    ShaulaAnnotationPreviewFlags flags) {
  if (annotation == NULL)
    return;

  gboolean show_selection =
      (flags & SHAULA_ANNOTATION_PREVIEW_SELECTION) != 0;
  gboolean show_edit_handles =
      show_selection && (flags & SHAULA_ANNOTATION_PREVIEW_HANDLES) != 0;

  cairo_save(cr);
  cairo_set_line_width(cr, annotation->stroke_width);
  cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
  cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
  set_annotation_color(cr, annotation->color, 1.0);

  switch (annotation->type) {
  case SHAULA_ANNOTATION_ARROW:
    draw_arrow_shape(cr, annotation);
    break;
  case SHAULA_ANNOTATION_TEXT: {
    PangoFontDescription *desc = NULL;
    PangoLayout *layout =
        create_text_layout(cr, "", annotation->data.text.font_size,
                           annotation->data.text.font_mode, &desc);
    char **lines = g_strsplit(annotation->data.text.text, "\n", -1);
    double y = annotation->data.text.position.y;
    for (int i = 0; lines[i] != NULL; i++) {
      ShaulaTextLineMetrics metrics = text_line_metrics(
          layout, lines[i], -1, annotation->data.text.position, y,
          annotation->data.text.font_size, annotation->data.text.align);
      cairo_move_to(cr, metrics.draw_x, metrics.draw_y);
      pango_cairo_show_layout(cr, layout);
      y += metrics.advance;
    }
    g_strfreev(lines);
    pango_font_description_free(desc);
    g_object_unref(layout);
    break;
  }
  case SHAULA_ANNOTATION_MEASURE:
    if (annotation->data.measure.rect_width > 0 &&
        annotation->data.measure.rect_height > 0) {
      double x0 = annotation->data.measure.start.x;
      double y0 = annotation->data.measure.start.y;
      double x1 = annotation->data.measure.end.x;
      double y1 = annotation->data.measure.end.y;
      cairo_rectangle(cr, x0, y0, x1 - x0, y1 - y0);
      cairo_stroke(cr);
      double foot = 6.0;
      cairo_set_line_width(cr, annotation->stroke_width);
      cairo_move_to(cr, x0, y0 - foot);
      cairo_line_to(cr, x0, y0 + foot);
      cairo_stroke(cr);
      cairo_move_to(cr, x1, y0 - foot);
      cairo_line_to(cr, x1, y0 + foot);
      cairo_stroke(cr);
      cairo_move_to(cr, x0 - foot, y0);
      cairo_line_to(cr, x0 + foot, y0);
      cairo_stroke(cr);
      cairo_move_to(cr, x0 - foot, y1);
      cairo_line_to(cr, x0 + foot, y1);
      cairo_stroke(cr);
    } else {
      cairo_move_to(cr, annotation->data.measure.start.x,
                    annotation->data.measure.start.y);
      cairo_line_to(cr, annotation->data.measure.end.x,
                    annotation->data.measure.end.y);
      cairo_stroke(cr);
    }
    draw_measure_label(cr, annotation);
    break;
  case SHAULA_ANNOTATION_RECTANGLE:
    rectangle_path(cr, annotation->data.rectangle.rect,
                   annotation->data.rectangle.corners);
    if (annotation->data.rectangle.filled) {
      set_annotation_color(cr, annotation->color, 0.22);
      cairo_fill_preserve(cr);
      set_annotation_color(cr, annotation->color, 1.0);
    }
    apply_arrow_stroke_style(cr, annotation->data.rectangle.stroke_style,
                             annotation->stroke_width);
    cairo_stroke(cr);
    break;
  case SHAULA_ANNOTATION_HIGHLIGHT:
    if (annotation->data.highlight.len > 0) {
      set_annotation_color(cr, annotation->color, 1.0);
      cairo_set_line_width(cr, annotation->stroke_width);
      draw_pen_path(cr, annotation->data.highlight);
    }
    break;
  case SHAULA_ANNOTATION_PEN:
    if (annotation->data.pen.len > 0) {
      draw_pen_path(cr, annotation->data.pen);
    }
    break;
  case SHAULA_ANNOTATION_IMAGE: {
    GdkPixbuf *pixbuf = annotation->data.image.pixbuf;
    ShaulaRect rect = shaula_rect_normalized(annotation->data.image.rect);
    if (pixbuf != NULL && !shaula_rect_is_empty(rect)) {
      int width = gdk_pixbuf_get_width(pixbuf);
      int height = gdk_pixbuf_get_height(pixbuf);
      if (width > 0 && height > 0) {
        cairo_save(cr);
        cairo_translate(cr, rect.x, rect.y);
        cairo_scale(cr, rect.width / (double)width,
                    rect.height / (double)height);
        gdk_cairo_set_source_pixbuf(cr, pixbuf, 0, 0);
        cairo_paint_with_alpha(cr, CLAMP(annotation->color.a, 0.0, 1.0));
        cairo_restore(cr);
      }
    }
    break;
  }
  }

  if (annotation->selected && show_selection) {
    if (annotation->type == SHAULA_ANNOTATION_RECTANGLE) {
      draw_rectangle_selection(cr, annotation->data.rectangle.rect);
      set_annotation_color(cr, annotation->color, 1.0);
      cairo_set_line_width(cr, annotation->stroke_width);
      apply_arrow_stroke_style(cr, annotation->data.rectangle.stroke_style,
                               annotation->stroke_width);
      rectangle_path(cr, annotation->data.rectangle.rect,
                     annotation->data.rectangle.corners);
      cairo_stroke(cr);
      if (show_edit_handles)
        draw_rectangle_handles(cr, annotation->data.rectangle.rect);
    } else {
      ShaulaRect selection_bounds =
          shaula_annotation_selection_bounds(annotation);
      shaula_annotation_draw_selection_box(cr, selection_bounds);
      if (show_edit_handles &&
          (annotation->type == SHAULA_ANNOTATION_IMAGE ||
           annotation->type == SHAULA_ANNOTATION_TEXT))
        draw_corner_handles(cr, selection_bounds);
    }
    if (annotation->type == SHAULA_ANNOTATION_ARROW) {
      if (show_edit_handles) {
        ShaulaPoint p0 = annotation->data.arrow.start;
        ShaulaPoint p2 = annotation->data.arrow.end;
        ShaulaPoint p1 =
            annotation->data.arrow.is_curved
                ? annotation->data.arrow.control
                : (ShaulaPoint){(p0.x + p2.x) / 2.0,
                                (p0.y + p2.y) / 2.0};
        ShaulaPoint mid = {0.25 * p0.x + 0.5 * p1.x + 0.25 * p2.x,
                           0.25 * p0.y + 0.5 * p1.y + 0.25 * p2.y};
        draw_round_handle(cr, mid);
        draw_round_handle(cr, p0);
        draw_round_handle(cr, p2);
      }
    }
  }

  cairo_restore(cr);
}

void shaula_annotation_draw(cairo_t *cr,
                            const ShaulaAnnotation *annotation) {
  shaula_annotation_draw_preview(
      cr, annotation,
      SHAULA_ANNOTATION_PREVIEW_SELECTION | SHAULA_ANNOTATION_PREVIEW_HANDLES);
}

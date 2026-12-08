/* Annotation model: ownership, cached bounds, and geometry edits. Painting and
 * text metrics live in preview_annotations_render.c; pointer, marquee, and
 * eraser queries live in preview_annotations_hit.c.
 */
#include "preview_annotations.h"
#include "preview_annotations_internal.h"

#include <math.h>
#include <string.h>

static ShaulaRect rect_from_points_c(ShaulaPoint a, ShaulaPoint b) {
  double x0 = MIN(a.x, b.x);
  double y0 = MIN(a.y, b.y);
  double x1 = MAX(a.x, b.x);
  double y1 = MAX(a.y, b.y);
  return (ShaulaRect){x0, y0, x1 - x0, y1 - y0};
}

static ShaulaRect rect_normalized_c(ShaulaRect rect) {
  if (rect.width < 0.0) {
    rect.x += rect.width;
    rect.width = -rect.width;
  }
  if (rect.height < 0.0) {
    rect.y += rect.height;
    rect.height = -rect.height;
  }
  return rect;
}

static ShaulaRect rect_expanded_c(ShaulaRect rect, double amount) {
  rect = rect_normalized_c(rect);
  return (ShaulaRect){rect.x - amount, rect.y - amount,
                      rect.width + 2.0 * amount,
                      rect.height + 2.0 * amount};
}

static ShaulaRect path_bounds_c(ShaulaPenPath path) {
  if (path.len <= 0)
    return (ShaulaRect){0, 0, 0, 0};

  double min_x = path.points[0].x;
  double min_y = path.points[0].y;
  double max_x = min_x;
  double max_y = min_y;
  for (int i = 1; i < path.len; i++) {
    min_x = MIN(min_x, path.points[i].x);
    min_y = MIN(min_y, path.points[i].y);
    max_x = MAX(max_x, path.points[i].x);
    max_y = MAX(max_y, path.points[i].y);
  }
  return (ShaulaRect){min_x, min_y, max_x - min_x, max_y - min_y};
}

static ShaulaRect rect_union_c(ShaulaRect a, ShaulaRect b) {
  double x0 = MIN(a.x, b.x);
  double y0 = MIN(a.y, b.y);
  double x1 = MAX(a.x + a.width, b.x + b.width);
  double y1 = MAX(a.y + a.height, b.y + b.height);
  return (ShaulaRect){x0, y0, x1 - x0, y1 - y0};
}

static ShaulaPoint quadratic_point_c(ShaulaPoint start, ShaulaPoint control,
                                     ShaulaPoint end, double t) {
  double inv = 1.0 - t;
  return (ShaulaPoint){
      inv * inv * start.x + 2.0 * inv * t * control.x + t * t * end.x,
      inv * inv * start.y + 2.0 * inv * t * control.y + t * t * end.y};
}

static ShaulaRect quadratic_bounds_c(ShaulaPoint start, ShaulaPoint control,
                                     ShaulaPoint end) {
  ShaulaRect bounds = rect_from_points_c(start, end);
  double denominator_x = start.x - 2.0 * control.x + end.x;
  double denominator_y = start.y - 2.0 * control.y + end.y;

  if (fabs(denominator_x) > 0.000001) {
    double t = (start.x - control.x) / denominator_x;
    if (t > 0.0 && t < 1.0) {
      ShaulaPoint point = quadratic_point_c(start, control, end, t);
      bounds = rect_union_c(bounds, (ShaulaRect){point.x, point.y, 0, 0});
    }
  }
  if (fabs(denominator_y) > 0.000001) {
    double t = (start.y - control.y) / denominator_y;
    if (t > 0.0 && t < 1.0) {
      ShaulaPoint point = quadratic_point_c(start, control, end, t);
      bounds = rect_union_c(bounds, (ShaulaRect){point.x, point.y, 0, 0});
    }
  }
  return bounds;
}

static ShaulaRect arrow_head_bounds_c(ShaulaPoint direction, ShaulaPoint end,
                                      double stroke_width) {
  double head_length = MAX(12.0, stroke_width * 4.5);
  double angle = atan2(end.y - direction.y, end.x - direction.x);
  ShaulaPoint points[] = {
      end,
      {end.x + cos(angle + G_PI - 0.42) * head_length,
       end.y + sin(angle + G_PI - 0.42) * head_length},
      {end.x + cos(angle + G_PI) * head_length * 0.65,
       end.y + sin(angle + G_PI) * head_length * 0.65},
      {end.x + cos(angle + G_PI + 0.42) * head_length,
       end.y + sin(angle + G_PI + 0.42) * head_length},
  };
  return path_bounds_c((ShaulaPenPath){points, 4, 4});
}

static ShaulaRect arrow_visual_bounds_c(const ShaulaAnnotation *annotation) {
  ShaulaPoint start = annotation->data.arrow.start;
  ShaulaPoint end = annotation->data.arrow.end;
  ShaulaRect bounds = annotation->data.arrow.is_curved
                          ? quadratic_bounds_c(start,
                                               annotation->data.arrow.control,
                                               end)
                          : rect_from_points_c(start, end);
  if (annotation->data.arrow.has_head) {
    ShaulaPoint direction = annotation->data.arrow.is_curved
                                ? annotation->data.arrow.control
                                : start;
    bounds = rect_union_c(
        bounds, arrow_head_bounds_c(direction, end, annotation->stroke_width));
  }
  return rect_expanded_c(bounds, annotation->stroke_width / 2.0);
}

static ShaulaRect arrow_bounds_c(const ShaulaAnnotation *annotation) {
  return rect_expanded_c(arrow_visual_bounds_c(annotation), 6.0);
}

/* Computes the point on the shaft where it should stop before the arrowhead.
 * This avoids overlap artifacts between the rounded cap and the filled head.
 */
ShaulaPoint shaula_annotation_arrow_shaft_end(ShaulaPoint dir_point,
                                              ShaulaPoint end,
                                              double stroke_width) {
  double head_len = MAX(12.0, stroke_width * 4.5);
  double dist = shaula_point_distance(dir_point, end);
  if (dist < 0.001)
    return end;
  double shorten = head_len * 0.55;
  if (shorten >= dist)
    return dir_point;
  double t = (dist - shorten) / dist;
  return (ShaulaPoint){dir_point.x + (end.x - dir_point.x) * t,
                       dir_point.y + (end.y - dir_point.y) * t};
}

static ShaulaAnnotation *annotation_alloc(ShaulaAnnotationType type,
                                          ShaulaColor color,
                                          double stroke_width) {
  ShaulaAnnotation *annotation = g_new0(ShaulaAnnotation, 1);
  annotation->type = type;
  annotation->color = color;
  annotation->stroke_width = stroke_width;
  return annotation;
}

static ShaulaRect line_bounds(ShaulaPoint start, ShaulaPoint end,
                              double padding) {
  return rect_expanded_c(rect_from_points_c(start, end), padding);
}

ShaulaAnnotation *shaula_annotation_new_arrow(ShaulaPoint start,
                                              ShaulaPoint end,
                                              ShaulaColor color,
                                              double stroke_width) {
  ShaulaAnnotation *annotation =
      annotation_alloc(SHAULA_ANNOTATION_ARROW, color, stroke_width);
  annotation->data.arrow.start = start;
  annotation->data.arrow.end = end;
  annotation->data.arrow.stroke_style = PREVIEW_ARROW_STROKE_SOLID;
  annotation->data.arrow.is_curved = FALSE;
  annotation->data.arrow.has_head = TRUE;
  shaula_annotation_update_bounds(annotation);
  return annotation;
}

ShaulaAnnotation *
shaula_annotation_new_text(ShaulaPoint position, const char *text,
                           ShaulaColor color, double font_size,
                           ShaulaTextAlign align,
                           ShaulaTextFontMode font_mode) {
  ShaulaAnnotation *annotation =
      annotation_alloc(SHAULA_ANNOTATION_TEXT, color, 1.0);
  annotation->data.text.position = position;
  annotation->data.text.text = g_strdup(text != NULL ? text : "");
  annotation->data.text.font_size = font_size;
  annotation->data.text.align = align;
  annotation->data.text.font_mode = font_mode;
  shaula_annotation_update_bounds(annotation);
  return annotation;
}

ShaulaAnnotation *shaula_annotation_new_measure(ShaulaPoint start,
                                                ShaulaPoint end,
                                                ShaulaColor color,
                                                double stroke_width) {
  ShaulaAnnotation *annotation =
      annotation_alloc(SHAULA_ANNOTATION_MEASURE, color, stroke_width);
  annotation->data.measure.start = start;
  annotation->data.measure.end = end;
  annotation->data.measure.distance_px = shaula_point_distance(start, end);
  annotation->data.measure.rect_width = 0;
  annotation->data.measure.rect_height = 0;
  shaula_annotation_update_bounds(annotation);
  return annotation;
}

ShaulaAnnotation *shaula_annotation_new_rectangle(ShaulaRect rect,
                                                  ShaulaColor color,
                                                  double stroke_width) {
  ShaulaAnnotation *annotation =
      annotation_alloc(SHAULA_ANNOTATION_RECTANGLE, color, stroke_width);
  annotation->data.rectangle.rect = shaula_rect_normalized(rect);
  annotation->data.rectangle.stroke_style = PREVIEW_ARROW_STROKE_DASHED;
  annotation->data.rectangle.corners = PREVIEW_RECTANGLE_CORNERS_ROUNDED;
  annotation->data.rectangle.filled = FALSE;
  shaula_annotation_update_bounds(annotation);
  return annotation;
}

static void copy_path_to_annotation(ShaulaPenPath *path,
                                    const ShaulaPoint *points, int len) {
  if (len > 0) {
    path->points = g_new(ShaulaPoint, len);
    memcpy(path->points, points, sizeof(ShaulaPoint) * len);
    path->len = len;
    path->cap = len;
  }
}

ShaulaAnnotation *shaula_annotation_new_highlight(const ShaulaPoint *points,
                                                  int len, ShaulaColor color,
                                                  double stroke_width) {
  ShaulaAnnotation *annotation =
      annotation_alloc(SHAULA_ANNOTATION_HIGHLIGHT, color, stroke_width);
  copy_path_to_annotation(&annotation->data.highlight, points, len);
  shaula_annotation_update_bounds(annotation);
  return annotation;
}

ShaulaAnnotation *shaula_annotation_new_pen(const ShaulaPoint *points, int len,
                                            ShaulaColor color,
                                            double stroke_width) {
  ShaulaAnnotation *annotation =
      annotation_alloc(SHAULA_ANNOTATION_PEN, color, stroke_width);
  copy_path_to_annotation(&annotation->data.pen, points, len);
  shaula_annotation_update_bounds(annotation);
  return annotation;
}

ShaulaAnnotation *shaula_annotation_new_image_take(GdkPixbuf *pixbuf,
                                                   ShaulaRect rect) {
  if (pixbuf == NULL)
    return NULL;
  rect = shaula_rect_normalized(rect);
  if (shaula_rect_is_empty(rect)) {
    g_object_unref(pixbuf);
    return NULL;
  }
  ShaulaAnnotation *annotation = annotation_alloc(
      SHAULA_ANNOTATION_IMAGE, (ShaulaColor){1.0, 1.0, 1.0, 1.0}, 0.0);
  if (annotation == NULL) {
    g_object_unref(pixbuf);
    return NULL;
  }
  annotation->data.image.pixbuf = pixbuf;
  annotation->data.image.rect = rect;
  shaula_annotation_update_bounds(annotation);
  return annotation;
}

ShaulaAnnotation *shaula_annotation_clone(const ShaulaAnnotation *annotation) {
  if (annotation == NULL)
    return NULL;
  ShaulaAnnotation *clone = annotation_alloc(
      annotation->type, annotation->color, annotation->stroke_width);
  clone->id = annotation->id;
  clone->selected = annotation->selected;
  clone->bounds = annotation->bounds;
  switch (annotation->type) {
  case SHAULA_ANNOTATION_ARROW:
    clone->data.arrow = annotation->data.arrow;
    break;
  case SHAULA_ANNOTATION_TEXT:
    clone->data.text.position = annotation->data.text.position;
    clone->data.text.font_size = annotation->data.text.font_size;
    clone->data.text.align = annotation->data.text.align;
    clone->data.text.font_mode = annotation->data.text.font_mode;
    clone->data.text.text = g_strdup(annotation->data.text.text);
    break;
  case SHAULA_ANNOTATION_MEASURE:
    clone->data.measure = annotation->data.measure;
    break;
  case SHAULA_ANNOTATION_RECTANGLE:
    clone->data.rectangle = annotation->data.rectangle;
    break;
  case SHAULA_ANNOTATION_HIGHLIGHT:
    clone->data.highlight.len = annotation->data.highlight.len;
    clone->data.highlight.cap = annotation->data.highlight.len;
    if (annotation->data.highlight.len > 0) {
      clone->data.highlight.points =
          g_new(ShaulaPoint, annotation->data.highlight.len);
      memcpy(clone->data.highlight.points, annotation->data.highlight.points,
             sizeof(ShaulaPoint) * annotation->data.highlight.len);
    }
    break;
  case SHAULA_ANNOTATION_PEN:
    clone->data.pen.len = annotation->data.pen.len;
    clone->data.pen.cap = annotation->data.pen.len;
    if (annotation->data.pen.len > 0) {
      clone->data.pen.points = g_new(ShaulaPoint, annotation->data.pen.len);
      memcpy(clone->data.pen.points, annotation->data.pen.points,
             sizeof(ShaulaPoint) * annotation->data.pen.len);
    }
    break;
  case SHAULA_ANNOTATION_IMAGE:
    clone->data.image.rect = annotation->data.image.rect;
    clone->data.image.pixbuf = annotation->data.image.pixbuf != NULL
                                   ? GDK_PIXBUF(
                                         g_object_ref(annotation->data.image.pixbuf))
                                   : NULL;
    break;
  }
  return clone;
}

void shaula_annotation_free(gpointer data) {
  ShaulaAnnotation *annotation = data;
  if (annotation == NULL)
    return;
  if (annotation->type == SHAULA_ANNOTATION_TEXT)
    g_free(annotation->data.text.text);
  if (annotation->type == SHAULA_ANNOTATION_HIGHLIGHT)
    g_free(annotation->data.highlight.points);
  if (annotation->type == SHAULA_ANNOTATION_PEN)
    g_free(annotation->data.pen.points);
  if (annotation->type == SHAULA_ANNOTATION_IMAGE &&
      annotation->data.image.pixbuf != NULL)
    g_object_unref(annotation->data.image.pixbuf);
  g_free(annotation);
}

GPtrArray *shaula_annotations_clone_array(GPtrArray *annotations) {
  GPtrArray *clone = g_ptr_array_new_with_free_func(shaula_annotation_free);
  if (annotations == NULL)
    return clone;
  for (guint i = 0; i < annotations->len; i++)
    g_ptr_array_add(clone,
                    shaula_annotation_clone(g_ptr_array_index(annotations, i)));
  return clone;
}

gboolean shaula_annotations_selected_bounds(GPtrArray *annotations,
                                             ShaulaRect *bounds_out) {
  if (annotations == NULL || bounds_out == NULL)
    return FALSE;

  gboolean found = FALSE;
  ShaulaRect bounds = {0};
  for (guint i = 0; i < annotations->len; i++) {
    ShaulaAnnotation *annotation = g_ptr_array_index(annotations, i);
    if (annotation == NULL || !annotation->selected)
      continue;
    bounds = found ? rect_union_c(bounds, annotation->bounds)
                   : annotation->bounds;
    found = TRUE;
  }

  if (found)
    *bounds_out = bounds;
  return found;
}

ShaulaRect
shaula_annotation_selection_bounds(const ShaulaAnnotation *annotation) {
  if (annotation == NULL)
    return (ShaulaRect){0, 0, 0, 0};
  if (annotation->type == SHAULA_ANNOTATION_ARROW)
    return arrow_visual_bounds_c(annotation);
  if (annotation->type == SHAULA_ANNOTATION_RECTANGLE)
    return rect_normalized_c(annotation->data.rectangle.rect);
  if (annotation->type == SHAULA_ANNOTATION_IMAGE)
    return rect_normalized_c(annotation->data.image.rect);
  return rect_normalized_c(annotation->bounds);
}

void shaula_annotation_update_bounds(ShaulaAnnotation *annotation) {
  if (annotation == NULL)
    return;
  switch (annotation->type) {
  case SHAULA_ANNOTATION_ARROW:
    annotation->bounds = arrow_bounds_c(annotation);
    break;
  case SHAULA_ANNOTATION_TEXT:
    annotation->bounds = shaula_annotation_text_bounds(
        annotation->data.text.position, annotation->data.text.text,
        annotation->data.text.font_size, annotation->data.text.align,
        annotation->data.text.font_mode);
    break;
  case SHAULA_ANNOTATION_MEASURE:
    annotation->data.measure.distance_px = shaula_point_distance(
        annotation->data.measure.start, annotation->data.measure.end);
    annotation->bounds = line_bounds(annotation->data.measure.start,
                                     annotation->data.measure.end,
                                     annotation->stroke_width + 18.0);
    break;
  case SHAULA_ANNOTATION_RECTANGLE:
    annotation->bounds = rect_expanded_c(annotation->data.rectangle.rect,
                                         annotation->stroke_width + 4.0);
    break;
  case SHAULA_ANNOTATION_HIGHLIGHT:
  case SHAULA_ANNOTATION_PEN: {
    ShaulaPenPath path = annotation->type == SHAULA_ANNOTATION_HIGHLIGHT
                             ? annotation->data.highlight
                             : annotation->data.pen;
    if (path.len <= 0) {
      annotation->bounds = (ShaulaRect){0, 0, 0, 0};
      break;
    }
    annotation->bounds = rect_expanded_c(
        path_bounds_c(path), annotation->stroke_width / 2.0 + 6.0);
    break;
  }
  case SHAULA_ANNOTATION_IMAGE:
    annotation->data.image.rect =
        shaula_rect_normalized(annotation->data.image.rect);
    annotation->bounds = annotation->data.image.rect;
    break;
  }
}

static gboolean projected_uniform_scale(ShaulaPoint fixed_corner,
                                         ShaulaPoint dragged_corner,
                                         ShaulaPoint pointer,
                                         double *scale_out) {
  ShaulaPoint origin_vector = {dragged_corner.x - fixed_corner.x,
                               dragged_corner.y - fixed_corner.y};
  ShaulaPoint pointer_vector = {pointer.x - fixed_corner.x,
                                pointer.y - fixed_corner.y};
  double denominator = origin_vector.x * origin_vector.x +
                       origin_vector.y * origin_vector.y;
  if (denominator <= 0.000001 || scale_out == NULL)
    return FALSE;
  double scale = (pointer_vector.x * origin_vector.x +
                  pointer_vector.y * origin_vector.y) /
                 denominator;
  if (!isfinite(scale))
    return FALSE;
  *scale_out = scale;
  return TRUE;
}

static double uniform_scale_limit_for_axis(double fixed, double delta,
                                           double minimum, double maximum) {
  if (fabs(delta) <= 0.000001)
    return G_MAXDOUBLE;
  double boundary = delta > 0.0 ? maximum : minimum;
  return (boundary - fixed) / delta;
}

static gboolean rects_close(ShaulaRect a, ShaulaRect b) {
  return fabs(a.x - b.x) < 0.0001 && fabs(a.y - b.y) < 0.0001 &&
         fabs(a.width - b.width) < 0.0001 &&
         fabs(a.height - b.height) < 0.0001;
}

gboolean shaula_annotation_resize_image_from_origin(
    ShaulaAnnotation *annotation, ShaulaRect origin_rect,
    ShaulaPoint fixed_corner, ShaulaPoint dragged_corner, ShaulaPoint pointer,
    ShaulaRect limits, double minimum_size) {
  if (annotation == NULL || annotation->type != SHAULA_ANNOTATION_IMAGE)
    return FALSE;

  origin_rect = rect_normalized_c(origin_rect);
  limits = rect_normalized_c(limits);
  if (shaula_rect_is_empty(origin_rect) || shaula_rect_is_empty(limits))
    return FALSE;

  double projected_scale = 0.0;
  if (!projected_uniform_scale(fixed_corner, dragged_corner, pointer,
                               &projected_scale))
    return FALSE;

  ShaulaPoint origin_vector = {dragged_corner.x - fixed_corner.x,
                               dragged_corner.y - fixed_corner.y};
  double maximum_scale = MIN(
      uniform_scale_limit_for_axis(
          fixed_corner.x, origin_vector.x, limits.x, limits.x + limits.width),
      uniform_scale_limit_for_axis(fixed_corner.y, origin_vector.y, limits.y,
                                   limits.y + limits.height));
  if (!isfinite(maximum_scale) || maximum_scale <= 0.0)
    return FALSE;

  double minimum_scale = MAX(
      MAX(0.0, minimum_size) / origin_rect.width,
      MAX(0.0, minimum_size) / origin_rect.height);
  minimum_scale = MIN(MAX(minimum_scale, 0.000001), maximum_scale);
  double scale = CLAMP(projected_scale, minimum_scale, maximum_scale);
  ShaulaPoint next_dragged = {
      fixed_corner.x + origin_vector.x * scale,
      fixed_corner.y + origin_vector.y * scale,
  };
  ShaulaRect next = rect_from_points_c(fixed_corner, next_dragged);
  next = shaula_rect_clamped_c(next, limits.x + limits.width,
                               limits.y + limits.height);
  next.x = MAX(next.x, limits.x);
  next.y = MAX(next.y, limits.y);

  ShaulaRect previous = annotation->data.image.rect;
  annotation->data.image.rect = next;
  shaula_annotation_update_bounds(annotation);
  return !rects_close(previous, annotation->data.image.rect);
}

static gboolean rect_is_inside_limits(ShaulaRect rect, ShaulaRect limits) {
  rect = rect_normalized_c(rect);
  limits = rect_normalized_c(limits);
  const double tolerance = 0.01;
  return rect.x >= limits.x - tolerance && rect.y >= limits.y - tolerance &&
         rect.x + rect.width <= limits.x + limits.width + tolerance &&
         rect.y + rect.height <= limits.y + limits.height + tolerance;
}

static ShaulaRect apply_text_scale_from_origin(
    ShaulaAnnotation *annotation, ShaulaPoint origin_position,
    double origin_font_size, double scale, ShaulaPoint fixed_corner,
    gboolean fixed_on_right, gboolean fixed_on_bottom) {
  annotation->data.text.position = origin_position;
  annotation->data.text.font_size =
      CLAMP(origin_font_size * scale, SHAULA_TEXT_FONT_SIZE_MIN,
            SHAULA_TEXT_FONT_SIZE_MAX);
  shaula_annotation_update_bounds(annotation);

  ShaulaRect bounds = shaula_annotation_selection_bounds(annotation);
  ShaulaPoint current_fixed = {
      fixed_on_right ? bounds.x + bounds.width : bounds.x,
      fixed_on_bottom ? bounds.y + bounds.height : bounds.y,
  };
  annotation->data.text.position.x += fixed_corner.x - current_fixed.x;
  annotation->data.text.position.y += fixed_corner.y - current_fixed.y;
  shaula_annotation_update_bounds(annotation);
  return shaula_annotation_selection_bounds(annotation);
}

gboolean shaula_annotation_resize_text_from_origin(
    ShaulaAnnotation *annotation, ShaulaPoint origin_position,
    double origin_font_size, ShaulaRect origin_bounds,
    ShaulaPoint fixed_corner, ShaulaPoint dragged_corner, ShaulaPoint pointer,
    ShaulaRect limits) {
  if (annotation == NULL || annotation->type != SHAULA_ANNOTATION_TEXT ||
      origin_font_size <= 0.0)
    return FALSE;

  origin_bounds = rect_normalized_c(origin_bounds);
  limits = rect_normalized_c(limits);
  if (shaula_rect_is_empty(origin_bounds) || shaula_rect_is_empty(limits))
    return FALSE;

  double projected_scale = 0.0;
  if (!projected_uniform_scale(fixed_corner, dragged_corner, pointer,
                               &projected_scale))
    return FALSE;

  ShaulaPoint origin_vector = {dragged_corner.x - fixed_corner.x,
                               dragged_corner.y - fixed_corner.y};
  double bounds_scale = MIN(
      uniform_scale_limit_for_axis(
          fixed_corner.x, origin_vector.x, limits.x, limits.x + limits.width),
      uniform_scale_limit_for_axis(fixed_corner.y, origin_vector.y, limits.y,
                                   limits.y + limits.height));
  double maximum_scale =
      MIN(SHAULA_TEXT_FONT_SIZE_MAX / origin_font_size, bounds_scale);
  if (!isfinite(maximum_scale) || maximum_scale <= 0.0)
    return FALSE;

  double minimum_scale = SHAULA_TEXT_FONT_SIZE_MIN / origin_font_size;
  minimum_scale = MIN(MAX(minimum_scale, 0.000001), maximum_scale);
  double scale = CLAMP(projected_scale, minimum_scale, maximum_scale);
  gboolean fixed_on_right = fixed_corner.x > dragged_corner.x;
  gboolean fixed_on_bottom = fixed_corner.y > dragged_corner.y;
  ShaulaRect next_bounds = apply_text_scale_from_origin(
      annotation, origin_position, origin_font_size, scale, fixed_corner,
      fixed_on_right, fixed_on_bottom);

  if (!rect_is_inside_limits(next_bounds, limits)) {
    ShaulaRect minimum_bounds = apply_text_scale_from_origin(
        annotation, origin_position, origin_font_size, minimum_scale,
        fixed_corner, fixed_on_right, fixed_on_bottom);
    if (rect_is_inside_limits(minimum_bounds, limits)) {
      double low = minimum_scale;
      double high = scale;
      for (int i = 0; i < 24; i++) {
        double middle = (low + high) * 0.5;
        ShaulaRect middle_bounds = apply_text_scale_from_origin(
            annotation, origin_position, origin_font_size, middle,
            fixed_corner, fixed_on_right, fixed_on_bottom);
        if (rect_is_inside_limits(middle_bounds, limits))
          low = middle;
        else
          high = middle;
      }
      (void)apply_text_scale_from_origin(
          annotation, origin_position, origin_font_size, low, fixed_corner,
          fixed_on_right, fixed_on_bottom);
    }
  }

  return fabs(annotation->data.text.position.x - origin_position.x) > 0.0001 ||
         fabs(annotation->data.text.position.y - origin_position.y) > 0.0001 ||
         fabs(annotation->data.text.font_size - origin_font_size) > 0.0001;
}

void shaula_annotation_move(ShaulaAnnotation *annotation, double dx,
                            double dy) {
  if (annotation == NULL)
    return;
  switch (annotation->type) {
  case SHAULA_ANNOTATION_ARROW:
    annotation->data.arrow.start.x += dx;
    annotation->data.arrow.start.y += dy;
    annotation->data.arrow.end.x += dx;
    annotation->data.arrow.end.y += dy;
    if (annotation->data.arrow.is_curved) {
      annotation->data.arrow.control.x += dx;
      annotation->data.arrow.control.y += dy;
    }
    break;
  case SHAULA_ANNOTATION_TEXT:
    annotation->data.text.position.x += dx;
    annotation->data.text.position.y += dy;
    break;
  case SHAULA_ANNOTATION_MEASURE:
    annotation->data.measure.start.x += dx;
    annotation->data.measure.start.y += dy;
    annotation->data.measure.end.x += dx;
    annotation->data.measure.end.y += dy;
    break;
  case SHAULA_ANNOTATION_RECTANGLE:
    annotation->data.rectangle.rect.x += dx;
    annotation->data.rectangle.rect.y += dy;
    break;
  case SHAULA_ANNOTATION_HIGHLIGHT:
    for (int i = 0; i < annotation->data.highlight.len; i++) {
      annotation->data.highlight.points[i].x += dx;
      annotation->data.highlight.points[i].y += dy;
    }
    break;
  case SHAULA_ANNOTATION_PEN:
    for (int i = 0; i < annotation->data.pen.len; i++) {
      annotation->data.pen.points[i].x += dx;
      annotation->data.pen.points[i].y += dy;
    }
    break;
  case SHAULA_ANNOTATION_IMAGE:
    annotation->data.image.rect.x += dx;
    annotation->data.image.rect.y += dy;
    break;
  }
  shaula_annotation_update_bounds(annotation);
}

static ShaulaRect rect_intersection_c(ShaulaRect a, ShaulaRect b) {
  a = rect_normalized_c(a);
  b = rect_normalized_c(b);
  double x0 = MAX(a.x, b.x);
  double y0 = MAX(a.y, b.y);
  double x1 = MIN(a.x + a.width, b.x + b.width);
  double y1 = MIN(a.y + a.height, b.y + b.height);
  return (ShaulaRect){x0, y0, MAX(0.0, x1 - x0), MAX(0.0, y1 - y0)};
}

gboolean shaula_annotation_apply_document_crop(ShaulaAnnotation *annotation,
                                                ShaulaRect crop) {
  if (annotation == NULL)
    return FALSE;
  crop = rect_normalized_c(crop);
  if (shaula_rect_is_empty(crop) ||
      !shaula_rect_intersects(annotation->bounds, crop))
    return FALSE;

  if (annotation->type != SHAULA_ANNOTATION_IMAGE) {
    shaula_annotation_move(annotation, -crop.x, -crop.y);
    return TRUE;
  }

  ShaulaRect rect = rect_normalized_c(annotation->data.image.rect);
  ShaulaRect visible = rect_intersection_c(rect, crop);
  GdkPixbuf *pixbuf = annotation->data.image.pixbuf;
  if (shaula_rect_is_empty(visible) || pixbuf == NULL || rect.width <= 0.0 ||
      rect.height <= 0.0)
    return FALSE;

  int source_width = gdk_pixbuf_get_width(pixbuf);
  int source_height = gdk_pixbuf_get_height(pixbuf);
  double scale_x = (double)source_width / rect.width;
  double scale_y = (double)source_height / rect.height;
  int source_x = CLAMP((int)floor((visible.x - rect.x) * scale_x), 0,
                       source_width - 1);
  int source_y = CLAMP((int)floor((visible.y - rect.y) * scale_y), 0,
                       source_height - 1);
  int source_right = CLAMP(
      (int)ceil((visible.x + visible.width - rect.x) * scale_x), source_x + 1,
      source_width);
  int source_bottom = CLAMP(
      (int)ceil((visible.y + visible.height - rect.y) * scale_y), source_y + 1,
      source_height);
  GdkPixbuf *sub = gdk_pixbuf_new_subpixbuf(
      pixbuf, source_x, source_y, source_right - source_x,
      source_bottom - source_y);
  if (sub == NULL)
    return FALSE;
  GdkPixbuf *copy = gdk_pixbuf_copy(sub);
  g_object_unref(sub);
  if (copy == NULL)
    return FALSE;

  g_object_unref(annotation->data.image.pixbuf);
  annotation->data.image.pixbuf = copy;
  annotation->data.image.rect =
      (ShaulaRect){visible.x - crop.x, visible.y - crop.y, visible.width,
                   visible.height};
  shaula_annotation_update_bounds(annotation);
  return TRUE;
}

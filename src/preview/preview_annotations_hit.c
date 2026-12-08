/* Read-only spatial queries over annotations: click ranking, marquee selection,
 * and eraser contact. Nothing here mutates or draws an annotation.
 */
#include "preview_annotations.h"
#include "preview_annotations_internal.h"

#include <math.h>

static double path_distance_to_point(ShaulaPenPath path, ShaulaPoint point) {
  if (path.len <= 0)
    return G_MAXDOUBLE;
  if (path.len == 1)
    return shaula_point_distance(point, path.points[0]);

  double best = G_MAXDOUBLE;
  for (int i = 1; i < path.len; i++) {
    double distance = shaula_point_distance_to_segment(
        point, path.points[i - 1], path.points[i]);
    if (distance < best)
      best = distance;
  }
  return best;
}

static double rectangle_edge_distance_to_point(ShaulaRect rect,
                                               ShaulaPoint point) {
  rect = shaula_rect_normalized(rect);
  ShaulaPoint top_left = {rect.x, rect.y};
  ShaulaPoint top_right = {rect.x + rect.width, rect.y};
  ShaulaPoint bottom_right = {rect.x + rect.width, rect.y + rect.height};
  ShaulaPoint bottom_left = {rect.x, rect.y + rect.height};
  double best = shaula_point_distance_to_segment(point, top_left, top_right);
  best = MIN(best,
             shaula_point_distance_to_segment(point, top_right, bottom_right));
  best = MIN(
      best, shaula_point_distance_to_segment(point, bottom_right, bottom_left));
  best =
      MIN(best, shaula_point_distance_to_segment(point, bottom_left, top_left));
  return best;
}

static double point_to_rect_distance(ShaulaPoint point, ShaulaRect rect) {
  rect = shaula_rect_normalized(rect);
  if (shaula_rect_contains_point(rect, point))
    return 0.0;
  double dx = MAX(MAX(rect.x - point.x, 0.0), point.x - (rect.x + rect.width));
  double dy = MAX(MAX(rect.y - point.y, 0.0), point.y - (rect.y + rect.height));
  return sqrt(dx * dx + dy * dy);
}

static double orientation(ShaulaPoint a, ShaulaPoint b, ShaulaPoint c) {
  return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

static gboolean value_between(double value, double a, double b) {
  return value >= MIN(a, b) - 0.0001 && value <= MAX(a, b) + 0.0001;
}

static gboolean segments_intersect(ShaulaPoint a, ShaulaPoint b,
                                   ShaulaPoint c, ShaulaPoint d) {
  double o1 = orientation(a, b, c);
  double o2 = orientation(a, b, d);
  double o3 = orientation(c, d, a);
  double o4 = orientation(c, d, b);
  if (((o1 > 0.0 && o2 < 0.0) || (o1 < 0.0 && o2 > 0.0)) &&
      ((o3 > 0.0 && o4 < 0.0) || (o3 < 0.0 && o4 > 0.0)))
    return TRUE;
  if (fabs(o1) <= 0.0001 && value_between(c.x, a.x, b.x) &&
      value_between(c.y, a.y, b.y))
    return TRUE;
  if (fabs(o2) <= 0.0001 && value_between(d.x, a.x, b.x) &&
      value_between(d.y, a.y, b.y))
    return TRUE;
  if (fabs(o3) <= 0.0001 && value_between(a.x, c.x, d.x) &&
      value_between(a.y, c.y, d.y))
    return TRUE;
  if (fabs(o4) <= 0.0001 && value_between(b.x, c.x, d.x) &&
      value_between(b.y, c.y, d.y))
    return TRUE;
  return FALSE;
}

static double segment_to_rect_distance(ShaulaPoint a, ShaulaPoint b,
                                       ShaulaRect rect) {
  rect = shaula_rect_normalized(rect);
  ShaulaPoint top_left = {rect.x, rect.y};
  ShaulaPoint top_right = {rect.x + rect.width, rect.y};
  ShaulaPoint bottom_right = {rect.x + rect.width, rect.y + rect.height};
  ShaulaPoint bottom_left = {rect.x, rect.y + rect.height};
  if (shaula_rect_contains_point(rect, a) || shaula_rect_contains_point(rect, b) ||
      segments_intersect(a, b, top_left, top_right) ||
      segments_intersect(a, b, top_right, bottom_right) ||
      segments_intersect(a, b, bottom_right, bottom_left) ||
      segments_intersect(a, b, bottom_left, top_left))
    return 0.0;

  double best = MIN(point_to_rect_distance(a, rect), point_to_rect_distance(b, rect));
  best = MIN(best, shaula_point_distance_to_segment(top_left, a, b));
  best = MIN(best, shaula_point_distance_to_segment(top_right, a, b));
  best = MIN(best, shaula_point_distance_to_segment(bottom_right, a, b));
  best = MIN(best, shaula_point_distance_to_segment(bottom_left, a, b));
  return best;
}

static double segment_to_segment_distance(ShaulaPoint a, ShaulaPoint b,
                                          ShaulaPoint c, ShaulaPoint d) {
  if (segments_intersect(a, b, c, d))
    return 0.0;
  double best = shaula_point_distance_to_segment(a, c, d);
  best = MIN(best, shaula_point_distance_to_segment(b, c, d));
  best = MIN(best, shaula_point_distance_to_segment(c, a, b));
  best = MIN(best, shaula_point_distance_to_segment(d, a, b));
  return best;
}

static double path_to_rect_distance(ShaulaPenPath path, ShaulaRect rect) {
  if (path.len <= 0)
    return G_MAXDOUBLE;
  if (path.len == 1)
    return point_to_rect_distance(path.points[0], rect);

  double best = G_MAXDOUBLE;
  for (int i = 1; i < path.len; i++)
    best = MIN(best,
               segment_to_rect_distance(path.points[i - 1], path.points[i], rect));
  return best;
}

static double path_to_segment_distance(ShaulaPenPath path, ShaulaPoint start,
                                       ShaulaPoint end) {
  if (path.len <= 0)
    return G_MAXDOUBLE;
  if (path.len == 1)
    return shaula_point_distance_to_segment(path.points[0], start, end);

  double best = G_MAXDOUBLE;
  for (int i = 1; i < path.len; i++)
    best = MIN(best, segment_to_segment_distance(path.points[i - 1],
                                                 path.points[i], start, end));
  return best;
}

static double rectangle_edge_distance_to_rect(ShaulaRect rectangle,
                                              ShaulaRect selection) {
  rectangle = shaula_rect_normalized(rectangle);
  selection = shaula_rect_normalized(selection);
  ShaulaPoint top_left = {rectangle.x, rectangle.y};
  ShaulaPoint top_right = {rectangle.x + rectangle.width, rectangle.y};
  ShaulaPoint bottom_right = {rectangle.x + rectangle.width,
                              rectangle.y + rectangle.height};
  ShaulaPoint bottom_left = {rectangle.x, rectangle.y + rectangle.height};
  double best = segment_to_rect_distance(top_left, top_right, selection);
  best = MIN(best, segment_to_rect_distance(top_right, bottom_right, selection));
  best = MIN(best, segment_to_rect_distance(bottom_right, bottom_left, selection));
  best = MIN(best, segment_to_rect_distance(bottom_left, top_left, selection));
  return best;
}

static double rectangle_edge_distance_to_segment(ShaulaRect rectangle,
                                                 ShaulaPoint start,
                                                 ShaulaPoint end) {
  rectangle = shaula_rect_normalized(rectangle);
  ShaulaPoint top_left = {rectangle.x, rectangle.y};
  ShaulaPoint top_right = {rectangle.x + rectangle.width, rectangle.y};
  ShaulaPoint bottom_right = {rectangle.x + rectangle.width,
                              rectangle.y + rectangle.height};
  ShaulaPoint bottom_left = {rectangle.x, rectangle.y + rectangle.height};
  double best = segment_to_segment_distance(top_left, top_right, start, end);
  best = MIN(best, segment_to_segment_distance(top_right, bottom_right, start, end));
  best = MIN(best, segment_to_segment_distance(bottom_right, bottom_left, start, end));
  best = MIN(best, segment_to_segment_distance(bottom_left, top_left, start, end));
  return best;
}

static ShaulaPoint arrow_curve_point(ShaulaPoint start, ShaulaPoint control,
                                     ShaulaPoint end, double t) {
  double inv = 1.0 - t;
  return (ShaulaPoint){
      inv * inv * start.x + 2.0 * inv * t * control.x + t * t * end.x,
      inv * inv * start.y + 2.0 * inv * t * control.y + t * t * end.y};
}

static double arrow_curve_distance_to_point(ShaulaPoint start,
                                            ShaulaPoint control,
                                            ShaulaPoint end,
                                            ShaulaPoint point) {
  double best = G_MAXDOUBLE;
  ShaulaPoint previous = start;
  for (int i = 1; i <= 24; i++) {
    ShaulaPoint current =
        arrow_curve_point(start, control, end, (double)i / 24.0);
    best =
        MIN(best, shaula_point_distance_to_segment(point, previous, current));
    previous = current;
  }
  return best;
}

static double arrow_curve_distance_to_rect(ShaulaPoint start,
                                           ShaulaPoint control,
                                           ShaulaPoint end,
                                           ShaulaRect rect) {
  double best = G_MAXDOUBLE;
  ShaulaPoint previous = start;
  for (int i = 1; i <= 24; i++) {
    ShaulaPoint current =
        arrow_curve_point(start, control, end, (double)i / 24.0);
    best = MIN(best, segment_to_rect_distance(previous, current, rect));
    previous = current;
  }
  return best;
}

static double arrow_curve_distance_to_segment(ShaulaPoint start,
                                              ShaulaPoint control,
                                              ShaulaPoint end,
                                              ShaulaPoint eraser_start,
                                              ShaulaPoint eraser_end) {
  double best = G_MAXDOUBLE;
  ShaulaPoint previous = start;
  for (int i = 1; i <= 24; i++) {
    ShaulaPoint current =
        arrow_curve_point(start, control, end, (double)i / 24.0);
    best = MIN(best, segment_to_segment_distance(previous, current,
                                                eraser_start, eraser_end));
    previous = current;
  }
  return best;
}

static gboolean point_in_polygon(ShaulaPoint point, const ShaulaPoint *polygon,
                                 int len) {
  gboolean inside = FALSE;
  for (int i = 0, j = len - 1; i < len; j = i++) {
    gboolean crosses =
        ((polygon[i].y > point.y) != (polygon[j].y > point.y)) &&
        (point.x < (polygon[j].x - polygon[i].x) *
                           (point.y - polygon[i].y) /
                           (polygon[j].y - polygon[i].y) +
                       polygon[i].x);
    if (crosses)
      inside = !inside;
  }
  return inside;
}

static gboolean polygon_intersects_rect(const ShaulaPoint *polygon, int len,
                                        ShaulaRect rect) {
  rect = shaula_rect_normalized(rect);
  ShaulaPoint top_left = {rect.x, rect.y};
  ShaulaPoint top_right = {rect.x + rect.width, rect.y};
  ShaulaPoint bottom_right = {rect.x + rect.width, rect.y + rect.height};
  ShaulaPoint bottom_left = {rect.x, rect.y + rect.height};
  ShaulaPoint rect_points[] = {top_left, top_right, bottom_right, bottom_left};

  for (int i = 0; i < len; i++) {
    if (shaula_rect_contains_point(rect, polygon[i]))
      return TRUE;
    ShaulaPoint next = polygon[(i + 1) % len];
    for (int edge = 0; edge < 4; edge++) {
      if (segments_intersect(polygon[i], next, rect_points[edge],
                             rect_points[(edge + 1) % 4]))
        return TRUE;
    }
  }

  for (int i = 0; i < 4; i++) {
    if (point_in_polygon(rect_points[i], polygon, len))
      return TRUE;
  }
  return FALSE;
}

static double polygon_to_segment_distance(const ShaulaPoint *polygon, int len,
                                          ShaulaPoint start, ShaulaPoint end) {
  if (point_in_polygon(start, polygon, len) ||
      point_in_polygon(end, polygon, len))
    return 0.0;

  double best = G_MAXDOUBLE;
  for (int i = 0; i < len; i++) {
    ShaulaPoint next = polygon[(i + 1) % len];
    best = MIN(best, segment_to_segment_distance(polygon[i], next, start, end));
  }
  return best;
}

static gboolean arrow_head_intersects_rect(const ShaulaAnnotation *annotation,
                                           ShaulaRect rect) {
  if (!annotation->data.arrow.has_head)
    return FALSE;

  ShaulaPoint end = annotation->data.arrow.end;
  ShaulaPoint dir_point = annotation->data.arrow.is_curved
                              ? annotation->data.arrow.control
                              : annotation->data.arrow.start;
  double head_len = MAX(12.0, annotation->stroke_width * 4.5);
  double angle = atan2(end.y - dir_point.y, end.x - dir_point.x);
  ShaulaPoint polygon[] = {
      end,
      {end.x + cos(angle + G_PI - 0.42) * head_len,
       end.y + sin(angle + G_PI - 0.42) * head_len},
      {end.x + cos(angle + G_PI) * head_len * 0.65,
       end.y + sin(angle + G_PI) * head_len * 0.65},
      {end.x + cos(angle + G_PI + 0.42) * head_len,
       end.y + sin(angle + G_PI + 0.42) * head_len},
  };
  return polygon_intersects_rect(polygon, 4, rect);
}

static gboolean arrow_head_intersects_segment(
    const ShaulaAnnotation *annotation, ShaulaPoint start, ShaulaPoint end,
    double radius) {
  if (!annotation->data.arrow.has_head)
    return FALSE;

  ShaulaPoint arrow_end = annotation->data.arrow.end;
  ShaulaPoint dir_point = annotation->data.arrow.is_curved
                              ? annotation->data.arrow.control
                              : annotation->data.arrow.start;
  double head_len = MAX(12.0, annotation->stroke_width * 4.5);
  double angle = atan2(arrow_end.y - dir_point.y, arrow_end.x - dir_point.x);
  ShaulaPoint polygon[] = {
      arrow_end,
      {arrow_end.x + cos(angle + G_PI - 0.42) * head_len,
       arrow_end.y + sin(angle + G_PI - 0.42) * head_len},
      {arrow_end.x + cos(angle + G_PI) * head_len * 0.65,
       arrow_end.y + sin(angle + G_PI) * head_len * 0.65},
      {arrow_end.x + cos(angle + G_PI + 0.42) * head_len,
       arrow_end.y + sin(angle + G_PI + 0.42) * head_len},
  };
  return polygon_to_segment_distance(polygon, 4, start, end) <= radius;
}

static int hit_kind_priority(ShaulaAnnotationHitKind kind) {
  switch (kind) {
  case SHAULA_ANNOTATION_HIT_HANDLE:
    return 4;
  case SHAULA_ANNOTATION_HIT_STROKE:
    return 3;
  case SHAULA_ANNOTATION_HIT_FILL:
    return 2;
  case SHAULA_ANNOTATION_HIT_TEXT_BOUNDS:
    return 1;
  case SHAULA_ANNOTATION_HIT_NONE:
    return 0;
  }
  return 0;
}

/* Selection contract: bounding boxes are only broad-phase rejection for
 * stroke-like annotations. Transparent rectangle interiors intentionally
 * return NONE so visually empty space can pass through to annotations behind.
 */
static ShaulaAnnotationHitKind annotation_hit_kind(ShaulaAnnotation *annotation,
                                                   ShaulaPoint point,
                                                   double tolerance) {
  if (annotation == NULL)
    return SHAULA_ANNOTATION_HIT_NONE;
  switch (annotation->type) {
  case SHAULA_ANNOTATION_ARROW:
    tolerance = MAX(tolerance, annotation->stroke_width / 2.0 + 3.0);
    if (!shaula_rect_contains_point(
            shaula_rect_expanded(annotation->bounds, tolerance), point))
      return SHAULA_ANNOTATION_HIT_NONE;
    if (annotation->data.arrow.is_curved) {
      if (arrow_curve_distance_to_point(
              annotation->data.arrow.start, annotation->data.arrow.control,
              annotation->data.arrow.end, point) <= tolerance)
        return SHAULA_ANNOTATION_HIT_STROKE;
    } else if (shaula_point_distance_to_segment(
                   point, annotation->data.arrow.start,
                   annotation->data.arrow.end) <= tolerance) {
      return SHAULA_ANNOTATION_HIT_STROKE;
    }
    if (shaula_point_distance(point, annotation->data.arrow.end) <=
        MAX(tolerance, annotation->stroke_width * 2.5))
      return SHAULA_ANNOTATION_HIT_STROKE;
    break;
  case SHAULA_ANNOTATION_MEASURE:
    if (shaula_point_distance_to_segment(point, annotation->data.measure.start,
                                         annotation->data.measure.end) <=
        tolerance)
      return SHAULA_ANNOTATION_HIT_STROKE;
    break;
  case SHAULA_ANNOTATION_RECTANGLE: {
    double stroke_tolerance =
        MAX(tolerance, annotation->stroke_width / 2.0 + 3.0);
    if (!shaula_rect_contains_point(
            shaula_rect_expanded(annotation->bounds, stroke_tolerance), point))
      return SHAULA_ANNOTATION_HIT_NONE;
    if (rectangle_edge_distance_to_point(annotation->data.rectangle.rect,
                                         point) <= stroke_tolerance)
      return SHAULA_ANNOTATION_HIT_STROKE;
    if (annotation->data.rectangle.filled &&
        shaula_rect_contains_point(
            shaula_rect_normalized(annotation->data.rectangle.rect), point))
      return SHAULA_ANNOTATION_HIT_FILL;
    break;
  }
  case SHAULA_ANNOTATION_TEXT:
    /* Text selection should match the visible dashed selection bounds. Extra
     * hit slop makes adjacent labels steal clicks from each other.
     */
    if (shaula_rect_contains_point(annotation->bounds, point))
      return SHAULA_ANNOTATION_HIT_TEXT_BOUNDS;
    break;
  case SHAULA_ANNOTATION_HIGHLIGHT:
    if (path_distance_to_point(annotation->data.highlight, point) <=
        MAX(tolerance, annotation->stroke_width / 2.0 + 3.0))
      return SHAULA_ANNOTATION_HIT_STROKE;
    break;
  case SHAULA_ANNOTATION_PEN:
    if (path_distance_to_point(annotation->data.pen, point) <=
        MAX(tolerance, annotation->stroke_width / 2.0 + 3.0))
      return SHAULA_ANNOTATION_HIT_STROKE;
    break;
  case SHAULA_ANNOTATION_IMAGE:
    if (shaula_rect_contains_point(
            shaula_rect_normalized(annotation->data.image.rect), point))
      return SHAULA_ANNOTATION_HIT_FILL;
    break;
  }
  return SHAULA_ANNOTATION_HIT_NONE;
}

ShaulaAnnotationHit shaula_annotations_hit_test_ranked(GPtrArray *annotations,
                                                       ShaulaPoint point,
                                                       double tolerance) {
  ShaulaAnnotationHit best = {NULL, SHAULA_ANNOTATION_HIT_NONE};
  if (annotations == NULL)
    return best;
  for (gint i = (gint)annotations->len - 1; i >= 0; i--) {
    ShaulaAnnotation *annotation = g_ptr_array_index(annotations, (guint)i);
    ShaulaAnnotationHitKind kind =
        annotation_hit_kind(annotation, point, tolerance);
    if (hit_kind_priority(kind) > hit_kind_priority(best.kind))
      best = (ShaulaAnnotationHit){annotation, kind};
  }
  return best;
}

ShaulaAnnotation *shaula_annotations_hit_test(GPtrArray *annotations,
                                              ShaulaPoint point,
                                              double tolerance) {
  return shaula_annotations_hit_test_ranked(annotations, point, tolerance)
      .annotation;
}

gboolean shaula_annotation_intersects_selection_rect(
    const ShaulaAnnotation *annotation, ShaulaRect rect) {
  if (annotation == NULL)
    return FALSE;
  rect = shaula_rect_normalized(rect);
  if (shaula_rect_is_empty(rect))
    return FALSE;

  double stroke_tolerance = MAX(1.0, annotation->stroke_width / 2.0);

  switch (annotation->type) {
  case SHAULA_ANNOTATION_ARROW: {
    double shaft_distance =
        annotation->data.arrow.is_curved
            ? arrow_curve_distance_to_rect(annotation->data.arrow.start,
                                           annotation->data.arrow.control,
                                           annotation->data.arrow.end, rect)
            : segment_to_rect_distance(annotation->data.arrow.start,
                                       annotation->data.arrow.has_head
                                           ? shaula_annotation_arrow_shaft_end(
                                                 annotation->data.arrow.start,
                                                 annotation->data.arrow.end,
                                                 annotation->stroke_width)
                                           : annotation->data.arrow.end,
                                       rect);
    return shaft_distance <= stroke_tolerance ||
           arrow_head_intersects_rect(annotation, rect);
  }
  case SHAULA_ANNOTATION_MEASURE:
    return segment_to_rect_distance(annotation->data.measure.start,
                                    annotation->data.measure.end,
                                    rect) <= stroke_tolerance;
  case SHAULA_ANNOTATION_RECTANGLE: {
    ShaulaRect rectangle = shaula_rect_normalized(annotation->data.rectangle.rect);
    if (annotation->data.rectangle.filled &&
        shaula_rect_intersects(rectangle, rect))
      return TRUE;
    return rectangle_edge_distance_to_rect(rectangle, rect) <= stroke_tolerance;
  }
  case SHAULA_ANNOTATION_HIGHLIGHT:
    return path_to_rect_distance(annotation->data.highlight, rect) <=
           stroke_tolerance;
  case SHAULA_ANNOTATION_PEN:
    return path_to_rect_distance(annotation->data.pen, rect) <= stroke_tolerance;
  case SHAULA_ANNOTATION_TEXT:
    return shaula_rect_intersects(annotation->bounds, rect);
  case SHAULA_ANNOTATION_IMAGE:
    return shaula_rect_intersects(
        shaula_rect_normalized(annotation->data.image.rect), rect);
  }

  return FALSE;
}

gboolean shaula_annotation_intersects_eraser_segment(
    const ShaulaAnnotation *annotation, ShaulaPoint start, ShaulaPoint end,
    double radius) {
  if (annotation == NULL || radius < 0.0)
    return FALSE;

  double stroke_tolerance = MAX(radius, annotation->stroke_width / 2.0 + radius);

  switch (annotation->type) {
  case SHAULA_ANNOTATION_ARROW: {
    ShaulaPoint shaft_end =
        annotation->data.arrow.has_head
            ? shaula_annotation_arrow_shaft_end(annotation->data.arrow.start,
                                                annotation->data.arrow.end,
                                                annotation->stroke_width)
            : annotation->data.arrow.end;
    double shaft_distance =
        annotation->data.arrow.is_curved
            ? arrow_curve_distance_to_segment(annotation->data.arrow.start,
                                              annotation->data.arrow.control,
                                              shaft_end, start, end)
            : segment_to_segment_distance(annotation->data.arrow.start,
                                          shaft_end, start, end);
    return shaft_distance <= stroke_tolerance ||
           arrow_head_intersects_segment(annotation, start, end, radius);
  }
  case SHAULA_ANNOTATION_MEASURE:
    return segment_to_segment_distance(annotation->data.measure.start,
                                       annotation->data.measure.end, start,
                                       end) <= stroke_tolerance;
  case SHAULA_ANNOTATION_RECTANGLE: {
    ShaulaRect rect = shaula_rect_normalized(annotation->data.rectangle.rect);
    if (annotation->data.rectangle.filled &&
        segment_to_rect_distance(start, end, rect) <= radius)
      return TRUE;
    return rectangle_edge_distance_to_segment(rect, start, end) <=
           stroke_tolerance;
  }
  case SHAULA_ANNOTATION_TEXT:
    return segment_to_rect_distance(start, end, annotation->bounds) <= radius;
  case SHAULA_ANNOTATION_HIGHLIGHT:
    return path_to_segment_distance(annotation->data.highlight, start, end) <=
           MAX(radius, annotation->stroke_width / 2.0 + radius);
  case SHAULA_ANNOTATION_PEN:
    return path_to_segment_distance(annotation->data.pen, start, end) <=
           MAX(radius, annotation->stroke_width / 2.0 + radius);
  case SHAULA_ANNOTATION_IMAGE:
    return segment_to_rect_distance(
               start, end,
               shaula_rect_normalized(annotation->data.image.rect)) <= radius;
  }
  return FALSE;
}

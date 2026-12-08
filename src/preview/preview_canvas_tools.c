/* Tool behavior behind canvas input: eraser trail and marking, hover color
 * sampling, text draft editing, and committing drawn shapes. These functions
 * change preview state but never paint to the canvas.
 */
#include "preview_canvas.h"
#include "preview_canvas_internal.h"

#include <math.h>

#include "preview_edit_session.h"
#include "preview_spotlight.h"
#include "preview_toolbar.h"

#define SHAULA_ERASER_TAIL_SAMPLE_PX 5.0

static double eraser_radius_image(ShaulaPreviewState *state) {
  double radius = state != NULL ? state->tool_defaults.eraser.size
                                : SHAULA_ERASER_SIZE_DEFAULT;
  return state != NULL && state->zoom > 0.0
             ? radius / state->zoom
             : radius;
}

static void eraser_prune_trail(ShaulaPreviewState *state, gint64 now_us) {
  if (state == NULL || state->eraser_trail == NULL)
    return;
  while (state->eraser_trail->len > 0) {
    ShaulaEraserTrailPoint first =
        g_array_index(state->eraser_trail, ShaulaEraserTrailPoint, 0);
    if (now_us - first.time_us <= SHAULA_ERASER_TAIL_RECENT_US)
      break;
    g_array_remove_index(state->eraser_trail, 0);
  }
}

static void eraser_append_trail_point(ShaulaPreviewState *state, double x,
                                      double y, gint64 time_us) {
  ShaulaEraserTrailPoint point = {x, y, time_us};
  g_array_append_val(state->eraser_trail, point);
}

void shaula_preview_canvas_eraser_add_trail_point(ShaulaPreviewState *state,
                                                  double x, double y,
                                                  gint64 now_us) {
  if (state == NULL || state->eraser_trail == NULL)
    return;
  eraser_prune_trail(state, now_us);
  if (state->eraser_trail->len == 0) {
    eraser_append_trail_point(state, x, y, now_us);
    return;
  }

  ShaulaEraserTrailPoint previous = g_array_index(
      state->eraser_trail, ShaulaEraserTrailPoint, state->eraser_trail->len - 1);
  double dx = x - previous.x;
  double dy = y - previous.y;
  double distance = hypot(dx, dy);
  if (distance < 0.25)
    return;

  int steps = MAX(1, (int)ceil(distance / SHAULA_ERASER_TAIL_SAMPLE_PX));
  for (int i = 1; i <= steps; i++) {
    double t = (double)i / (double)steps;
    gint64 time =
        previous.time_us + (gint64)((double)(now_us - previous.time_us) * t);
    eraser_append_trail_point(state, previous.x + dx * t, previous.y + dy * t,
                              time);
  }
}

static gboolean eraser_tail_fade_tick(gpointer data) {
  ShaulaPreviewState *state = data;
  if (state == NULL)
    return G_SOURCE_REMOVE;
  gint64 now = g_get_monotonic_time();
  if (!state->eraser_tail_fading ||
      now - state->eraser_tail_fade_start_us >= SHAULA_ERASER_TAIL_FADE_US) {
    state->eraser_tail_fading = FALSE;
    state->eraser_tail_timeout_id = 0;
    if (state->eraser_trail != NULL)
      g_array_set_size(state->eraser_trail, 0);
    shaula_preview_queue_draw(state);
    return G_SOURCE_REMOVE;
  }
  shaula_preview_queue_draw(state);
  return G_SOURCE_CONTINUE;
}

void shaula_preview_canvas_eraser_start_tail_fade(ShaulaPreviewState *state) {
  if (state == NULL || state->eraser_trail == NULL ||
      state->eraser_trail->len == 0)
    return;
  state->eraser_tail_fading = TRUE;
  state->eraser_tail_fade_start_us = g_get_monotonic_time();
  eraser_prune_trail(state, state->eraser_tail_fade_start_us);
  if (state->eraser_tail_timeout_id == 0)
    state->eraser_tail_timeout_id =
        g_timeout_add(16, eraser_tail_fade_tick, state);
}

gboolean shaula_preview_canvas_eraser_mark_segment(ShaulaPreviewState *state,
                                                   ShaulaPoint start,
                                                   ShaulaPoint end) {
  if (state == NULL || state->document.annotations == NULL ||
      state->eraser_pending_annotation_ids == NULL)
    return FALSE;

  guint previous_pending_count = state->eraser_pending_annotation_ids->len;
  ShaulaPoint image_start =
      shaula_preview_canvas_screen_to_image(state, start.x, start.y);
  ShaulaPoint image_end =
      shaula_preview_canvas_screen_to_image(state, end.x, end.y);
  double radius = eraser_radius_image(state);
  for (guint i = 0; i < state->document.annotations->len; i++) {
    ShaulaAnnotation *annotation =
        g_ptr_array_index(state->document.annotations, i);
    if (annotation == NULL ||
        shaula_preview_is_annotation_pending_erase(state, annotation))
      continue;
    if (shaula_preview_edit_matches(
            annotation, (ShaulaPreviewEditQuery){
                            .kind = SHAULA_PREVIEW_EDIT_QUERY_ERASER,
                            .start = image_start,
                            .end = image_end,
                            .tolerance = radius})) {
      int id = annotation->id;
      g_array_append_val(state->eraser_pending_annotation_ids, id);
    }
  }
  if (state->eraser_pending_annotation_ids->len > previous_pending_count) {
    state->operation_changed = TRUE;
    return TRUE;
  }
  return FALSE;
}

gboolean shaula_preview_canvas_image_point_to_pixel(ShaulaPreviewState *state,
                                                    ShaulaPoint point, int *px,
                                                    int *py) {
  int width = shaula_preview_image_width(state);
  int height = shaula_preview_image_height(state);
  if (width <= 0 || height <= 0 || point.x < 0.0 || point.y < 0.0 ||
      point.x >= (double)width || point.y >= (double)height)
    return FALSE;
  *px = CLAMP((int)floor(point.x), 0, width - 1);
  *py = CLAMP((int)floor(point.y), 0, height - 1);
  return TRUE;
}

/* The hover readout samples document pixels in image coordinates, not GTK
 * chrome or transient editor UI. Rendering only a translated 1x1 surface keeps
 * motion updates cheap while matching export composition for stored
 * annotations and document effects.
 */
static gboolean sample_composited_pixel(ShaulaPreviewState *state, int px,
                                        int py, ShaulaColor *color) {
  cairo_surface_t *surface =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
  if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
    cairo_surface_destroy(surface);
    return FALSE;
  }

  cairo_t *cr = cairo_create(surface);
  cairo_translate(cr, -(double)px, -(double)py);
  gdk_cairo_set_source_pixbuf(cr, state->document.image, 0, 0);
  cairo_paint(cr);

  cairo_save(cr);
  cairo_rectangle(cr, px, py, 1, 1);
  cairo_clip(cr);
  shaula_preview_draw_spotlight_effect(state, cr);
  for (guint i = 0; state->document.annotations != NULL && i < state->document.annotations->len;
       i++) {
    ShaulaAnnotation *annotation = g_ptr_array_index(state->document.annotations, i);
    gboolean selected = annotation->selected;
    annotation->selected = FALSE;
    shaula_annotation_draw(cr, annotation);
    annotation->selected = selected;
  }
  cairo_restore(cr);
  cairo_destroy(cr);

  cairo_surface_flush(surface);
  unsigned char *data = cairo_image_surface_get_data(surface);
  guint32 pixel = *(guint32 *)data;
  guint8 b = pixel & 0xff;
  guint8 g = (pixel >> 8) & 0xff;
  guint8 r = (pixel >> 16) & 0xff;
  guint8 a = (pixel >> 24) & 0xff;
  if (a > 0) {
    color->r = CLAMP(((double)r * 255.0) / ((double)a * 255.0), 0.0, 1.0);
    color->g = CLAMP(((double)g * 255.0) / ((double)a * 255.0), 0.0, 1.0);
    color->b = CLAMP(((double)b * 255.0) / ((double)a * 255.0), 0.0, 1.0);
  } else {
    color->r = 0.0;
    color->g = 0.0;
    color->b = 0.0;
  }
  color->a = (double)a / 255.0;
  cairo_surface_destroy(surface);
  return TRUE;
}

gboolean shaula_preview_canvas_update_hover_color(ShaulaPreviewState *state,
                                                  double x, double y) {
  if (state == NULL || state->document.image == NULL)
    return FALSE;
  ShaulaPoint image_point = shaula_preview_canvas_screen_to_image(state, x, y);
  int px = 0;
  int py = 0;
  if (!shaula_preview_canvas_image_point_to_pixel(state, image_point, &px, &py))
    return FALSE;

  ShaulaColor color;
  if (!sample_composited_pixel(state, px, py, &color))
    return FALSE;

  gboolean changed = !state->hover_color_valid ||
                     (int)floor(state->hover_image_point.x) != px ||
                     (int)floor(state->hover_image_point.y) != py ||
                     fabs(state->hover_color.r - color.r) > 0.0001 ||
                     fabs(state->hover_color.g - color.g) > 0.0001 ||
                     fabs(state->hover_color.b - color.b) > 0.0001 ||
                     fabs(state->hover_color.a - color.a) > 0.0001;
  if (!changed)
    return TRUE;

  state->hover_color_valid = TRUE;
  state->hover_image_point = (ShaulaPoint){(double)px, (double)py};
  state->hover_color = color;
  shaula_color_to_hex(color, state->hover_hex);
  if (state->color_hex_label != NULL)
    gtk_label_set_text(GTK_LABEL(state->color_hex_label), state->hover_hex);
  if (state->color_swatch != NULL)
    gtk_widget_queue_draw(state->color_swatch);
  return TRUE;
}

gboolean shaula_preview_canvas_update_hover_color_from_pointer(
    ShaulaPreviewState *state) {
  if (state == NULL || state->area == NULL)
    return FALSE;

  /* Tab copy must not depend on a prior motion event. Query the current GDK
   * pointer position on the preview surface, then translate it into drawing
   * area coordinates before using the normal canvas-to-image mapping.
   */
  GtkNative *native = gtk_widget_get_native(state->area);
  if (native == NULL)
    return FALSE;
  GdkSurface *surface = gtk_native_get_surface(native);
  if (surface == NULL)
    return FALSE;
  GdkSeat *seat =
      gdk_display_get_default_seat(gdk_surface_get_display(surface));
  GdkDevice *pointer = seat != NULL ? gdk_seat_get_pointer(seat) : NULL;
  if (pointer == NULL)
    return FALSE;

  double surface_x = 0.0;
  double surface_y = 0.0;
  if (!gdk_surface_get_device_position(surface, pointer, &surface_x, &surface_y,
                                       NULL))
    return FALSE;

  double native_x = 0.0;
  double native_y = 0.0;
  double area_x = 0.0;
  double area_y = 0.0;
  gtk_native_get_surface_transform(native, &native_x, &native_y);
  if (!gtk_widget_translate_coordinates(GTK_WIDGET(native), state->area,
                                        surface_x - native_x,
                                        surface_y - native_y, &area_x, &area_y))
    return FALSE;
  return shaula_preview_canvas_update_hover_color(state, area_x, area_y);
}

char *shaula_preview_canvas_text_view_contents(GtkTextView *view) {
  GtkTextBuffer *buffer = gtk_text_view_get_buffer(view);
  GtkTextIter start;
  GtkTextIter end;
  gtk_text_buffer_get_bounds(buffer, &start, &end);
  return gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
}

static ShaulaAnnotation *annotation_by_id(ShaulaPreviewState *state, int id) {
  if (state == NULL || state->document.annotations == NULL || id <= 0)
    return NULL;
  for (guint i = 0; i < state->document.annotations->len; i++) {
    ShaulaAnnotation *annotation =
        g_ptr_array_index(state->document.annotations, i);
    if (annotation != NULL && annotation->id == id)
      return annotation;
  }
  return NULL;
}

static gboolean text_style_equals_defaults(const ShaulaAnnotation *annotation,
                                           const ShaulaPreviewState *state) {
  if (annotation == NULL || state == NULL)
    return FALSE;
  const ShaulaColor *a = &annotation->color;
  const ShaulaColor *b = &state->tool_defaults.text.color;
  return fabs(a->r - b->r) <= 0.0001 && fabs(a->g - b->g) <= 0.0001 &&
         fabs(a->b - b->b) <= 0.0001 && fabs(a->a - b->a) <= 0.0001 &&
         fabs(annotation->data.text.font_size -
              state->tool_defaults.text.font_size) <= 0.0001 &&
         annotation->data.text.align == state->tool_defaults.text.align &&
         annotation->data.text.font_mode == state->tool_defaults.text.font_mode;
}

static void apply_text_tool_defaults_from_annotation(
    ShaulaPreviewState *state, const ShaulaAnnotation *annotation) {
  if (state == NULL || annotation == NULL ||
      annotation->type != SHAULA_ANNOTATION_TEXT)
    return;
  state->tool_defaults.text.color = annotation->color;
  state->tool_defaults.text.font_size = annotation->data.text.font_size;
  state->tool_defaults.text.align = annotation->data.text.align;
  state->tool_defaults.text.font_mode = annotation->data.text.font_mode;
}

static void select_text_after_commit(ShaulaPreviewState *state,
                                     ShaulaAnnotation *annotation) {
  if (state == NULL)
    return;
  state->active_tool = SHAULA_TOOL_SELECT;
  if (annotation != NULL)
    shaula_annotation_editor_select_only(state, annotation);
  shaula_properties_hud_set_panel(&state->properties_hud,
                                  SHAULA_PROPERTIES_PANEL_TEXT);
  if (state->area != NULL)
    gtk_widget_set_cursor_from_name(state->area, "default");
  shaula_preview_toolbar_update_tool_state(state);
  shaula_preview_toolbar_update_selection_state(state);
}

void shaula_preview_commit_text_pending(ShaulaPreviewState *state) {
  if (state == NULL || state->text_entry == NULL)
    return;
  char *text = shaula_preview_canvas_text_view_contents(
      GTK_TEXT_VIEW(state->text_entry));
  char *trimmed = g_strdup(text != NULL ? text : "");
  g_strstrip(trimmed);
  int editing_id = state->text_editing_id;
  ShaulaAnnotation *editing = annotation_by_id(state, editing_id);
  gboolean keep_selected = FALSE;
  ShaulaAnnotation *committed = NULL;

  if (editing != NULL) {
    if (trimmed[0] == '\0') {
      /* Clearing all characters deletes the re-edited annotation. */
      shaula_annotation_editor_select_only(state, editing);
      shaula_annotation_editor_delete_selected(state);
    } else {
      const char *previous =
          editing->data.text.text != NULL ? editing->data.text.text : "";
      gboolean content_changed = g_strcmp0(previous, text) != 0;
      gboolean style_changed = !text_style_equals_defaults(editing, state);
      if (content_changed || style_changed) {
        shaula_preview_push_undo_action(state, "edit text");
        g_free(editing->data.text.text);
        editing->data.text.text = g_strdup(text != NULL ? text : "");
        editing->color = state->tool_defaults.text.color;
        editing->color.a = 1.0;
        editing->data.text.font_size = state->tool_defaults.text.font_size;
        editing->data.text.align = state->tool_defaults.text.align;
        editing->data.text.font_mode = state->tool_defaults.text.font_mode;
        editing->data.text.position = state->text_anchor_image;
        shaula_annotation_update_bounds(editing);
        state->document.modified = TRUE;
        shaula_preview_toolbar_update_history_state(state);
      }
      committed = editing;
      keep_selected = TRUE;
    }
  } else if (trimmed[0] != '\0') {
    ShaulaAnnotation *annotation = shaula_annotation_new_text(
        state->text_anchor_image, text, state->tool_defaults.text.color,
        state->tool_defaults.text.font_size, state->tool_defaults.text.align,
        state->tool_defaults.text.font_mode);
    shaula_annotation_editor_add_annotation(state, annotation);
    committed = annotation;
    keep_selected = TRUE;
  }

  g_free(trimmed);
  g_free(text);
  shaula_preview_cancel_operation(state);
  if (keep_selected)
    select_text_after_commit(state, committed);
}

static gboolean on_text_entry_key(GtkEventControllerKey *controller,
                                  guint keyval, guint keycode,
                                  GdkModifierType modifiers, gpointer data) {
  (void)controller;
  (void)keycode;
  ShaulaPreviewState *state = data;
  if (keyval == GDK_KEY_Escape) {
    shaula_preview_commit_text_pending(state);
    return TRUE;
  }
  if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter) {
    if ((modifiers & GDK_CONTROL_MASK) != 0) {
      shaula_preview_commit_text_pending(state);
      return TRUE;
    }
    return FALSE;
  }
  return FALSE;
}

static void on_text_buffer_changed(GtkTextBuffer *buffer, gpointer data) {
  (void)buffer;
  shaula_preview_queue_draw(data);
}

static void on_text_buffer_mark_set(GtkTextBuffer *buffer, GtkTextIter *iter,
                                    GtkTextMark *mark, gpointer data) {
  (void)iter;
  if (mark == gtk_text_buffer_get_insert(buffer))
    shaula_preview_queue_draw(data);
}

void shaula_preview_canvas_begin_text_entry(ShaulaPreviewState *state,
                                            ShaulaPoint image_point,
                                            const char *initial_text,
                                            int editing_id) {
  if (state == NULL || state->canvas_overlay == NULL)
    return;
  shaula_preview_cancel_operation(state);
  shaula_annotation_editor_clear_selection(state);
  shaula_preview_clear_region_selection(state);

  GtkWidget *entry = gtk_text_view_new();
  state->text_entry = entry;
  state->text_anchor_image = image_point;
  state->text_editing_id = editing_id > 0 ? editing_id : 0;
  state->operation = SHAULA_OPERATION_TEXT;

  /* The GtkTextView is only the input buffer. The visible draft is rendered
   * as an annotation in image coordinates so it cannot drift from commit.
   */
  gtk_widget_set_opacity(entry, 0.0);
  gtk_widget_set_size_request(entry, 1, 1);
  gtk_text_view_set_accepts_tab(GTK_TEXT_VIEW(entry), FALSE);
  gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(entry), GTK_WRAP_NONE);
  gtk_text_view_set_left_margin(GTK_TEXT_VIEW(entry), 0);
  gtk_text_view_set_right_margin(GTK_TEXT_VIEW(entry), 0);
  gtk_text_view_set_top_margin(GTK_TEXT_VIEW(entry), 0);
  gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(entry), 0);
  gtk_widget_set_hexpand(entry, FALSE);
  gtk_widget_set_vexpand(entry, FALSE);
  gtk_widget_set_halign(entry, GTK_ALIGN_START);
  gtk_widget_set_valign(entry, GTK_ALIGN_START);
  gtk_widget_set_margin_start(entry, 0);
  gtk_widget_set_margin_top(entry, 0);
  gtk_overlay_add_overlay(GTK_OVERLAY(state->canvas_overlay), entry);

  GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(entry));
  if (initial_text != NULL && initial_text[0] != '\0') {
    gtk_text_buffer_set_text(buffer, initial_text, -1);
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(buffer, &end);
    gtk_text_buffer_place_cursor(buffer, &end);
  }
  g_signal_connect(buffer, "changed", G_CALLBACK(on_text_buffer_changed),
                   state);
  g_signal_connect(buffer, "mark-set", G_CALLBACK(on_text_buffer_mark_set),
                   state);
  GtkEventController *keys = gtk_event_controller_key_new();
  g_signal_connect(keys, "key-pressed", G_CALLBACK(on_text_entry_key), state);
  gtk_widget_add_controller(entry, keys);

  shaula_properties_hud_set_panel(&state->properties_hud,
                                  SHAULA_PROPERTIES_PANEL_TEXT);
  shaula_properties_hud_sync_widgets(state);
  gtk_widget_grab_focus(entry);
  shaula_preview_queue_draw(state);
}

void shaula_preview_canvas_begin_text_entry_for_annotation(
    ShaulaPreviewState *state, ShaulaAnnotation *annotation) {
  if (state == NULL || annotation == NULL ||
      annotation->type != SHAULA_ANNOTATION_TEXT)
    return;
  apply_text_tool_defaults_from_annotation(state, annotation);
  shaula_preview_canvas_begin_text_entry(state, annotation->data.text.position,
                                         annotation->data.text.text,
                                         annotation->id);
}

gboolean
shaula_preview_canvas_begin_text_entry_for_id(ShaulaPreviewState *state,
                                              int id) {
  ShaulaAnnotation *annotation = annotation_by_id(state, id);
  if (annotation == NULL)
    return FALSE;
  shaula_preview_canvas_begin_text_entry_for_annotation(state, annotation);
  return TRUE;
}

void shaula_preview_canvas_finish_shape_annotation(ShaulaPreviewState *state) {
  ShaulaAnnotation *annotation = NULL;
  switch (state->operation) {
  case SHAULA_OPERATION_ARROW:
  case SHAULA_OPERATION_LINE:
    if (shaula_point_distance(state->drag_start_image,
                              state->drag_current_image) >= 3.0)
      annotation = shaula_annotation_new_arrow(
          state->drag_start_image, state->drag_current_image,
          state->tool_defaults.arrow_line.color,
          state->tool_defaults.arrow_line.stroke_width);
    if (annotation != NULL) {
      annotation->data.arrow.stroke_style =
          state->tool_defaults.arrow_line.stroke_style;
      if (state->operation == SHAULA_OPERATION_LINE)
        annotation->data.arrow.has_head = FALSE;
    }
    break;
  case SHAULA_OPERATION_RECTANGLE: {
    ShaulaRect rect = shaula_rect_from_points(state->drag_start_image,
                                              state->drag_current_image);
    if (rect.width >= 3.0 && rect.height >= 3.0)
      annotation = shaula_annotation_new_rectangle(
          rect, state->tool_defaults.rectangle.color,
          state->tool_defaults.rectangle.stroke_width);
    if (annotation != NULL) {
      annotation->data.rectangle.stroke_style =
          state->tool_defaults.rectangle.stroke_style;
      annotation->data.rectangle.corners = state->tool_defaults.rectangle.corners;
      annotation->data.rectangle.filled = state->tool_defaults.rectangle.filled;
      shaula_annotation_update_bounds(annotation);
    }
    break;
  }
  case SHAULA_OPERATION_HIGHLIGHT:
    if (state->draft_pen_points != NULL && state->draft_pen_points->len >= 2) {
      annotation = shaula_annotation_new_highlight(
          (ShaulaPoint *)state->draft_pen_points->data,
          (int)state->draft_pen_points->len,
          state->tool_defaults.highlight.color,
          state->tool_defaults.highlight.stroke_width);
    }
    break;
  case SHAULA_OPERATION_MEASURE:
    if (shaula_point_distance(state->drag_start_image,
                              state->drag_current_image) >= 3.0)
      annotation = shaula_annotation_new_measure(
          state->drag_start_image, state->drag_current_image,
          state->tool_defaults.measure.color,
          state->tool_defaults.measure.stroke_width);
    break;
  case SHAULA_OPERATION_PEN:
    if (state->draft_pen_points != NULL && state->draft_pen_points->len >= 2) {
      annotation = shaula_annotation_new_pen(
          (ShaulaPoint *)state->draft_pen_points->data,
          (int)state->draft_pen_points->len, state->tool_defaults.pen.color,
          state->tool_defaults.pen.stroke_width);
    }
    break;
  case SHAULA_OPERATION_CROP:
  case SHAULA_OPERATION_ERASE_ANNOTATIONS:
  case SHAULA_OPERATION_MOVE:
  case SHAULA_OPERATION_BEND_ARROW:
  case SHAULA_OPERATION_RESIZE_ANNOTATION:
  case SHAULA_OPERATION_SELECT_REGION:
  case SHAULA_OPERATION_SPOTLIGHT:
  case SHAULA_OPERATION_NONE:
  case SHAULA_OPERATION_PAN:
  case SHAULA_OPERATION_TEXT:
    break;
  }

  if (annotation != NULL) {
    gboolean keep_selected =
        annotation->type == SHAULA_ANNOTATION_RECTANGLE;

    if (keep_selected) {
      shaula_annotation_editor_add_annotation(state, annotation);
      state->active_tool = SHAULA_TOOL_SELECT;
      shaula_preview_toolbar_update_tool_state(state);
      if (state->area != NULL)
        gtk_widget_set_cursor_from_name(state->area, "default");
    } else {
      /* Pen, Highlight, and Measure are continuous-drawing tools: drop the
       * just-committed selection so the next stroke is unobstructed. The
       * tool-defaults HUD must stay visible; for Pen/Highlight it was opened
       * on tool activation, but Measure only opens through selection today,
       * so re-assert its panel here.
       */
      ShaulaPropertiesPanel tool_panel = SHAULA_PROPERTIES_PANEL_NONE;
      switch (annotation->type) {
      case SHAULA_ANNOTATION_PEN:
        tool_panel = SHAULA_PROPERTIES_PANEL_PEN;
        break;
      case SHAULA_ANNOTATION_HIGHLIGHT:
        tool_panel = SHAULA_PROPERTIES_PANEL_HIGHLIGHT;
        break;
      case SHAULA_ANNOTATION_MEASURE:
        tool_panel = SHAULA_PROPERTIES_PANEL_MEASURE;
        break;
      default:
        break;
      }
      shaula_annotation_editor_add_annotation_unselected(state, annotation);
      if (tool_panel != SHAULA_PROPERTIES_PANEL_NONE) {
        shaula_properties_hud_set_panel(&state->properties_hud, tool_panel);
        shaula_preview_toolbar_update_selection_state(state);
      }
    }
  }
}

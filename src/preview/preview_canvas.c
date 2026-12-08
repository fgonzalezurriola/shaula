/* Canvas widget assembly and GTK input routing. Tool side effects live in
 * preview_canvas_tools.c and painting in preview_canvas_render.c.
 */
#include "preview_canvas.h"
#include "preview_canvas_internal.h"

#include <math.h>
#include <string.h>

#include "preview_commands.h"
#include "preview_edit_session.h"
#include "preview_measure.h"
#include "preview_properties_panel.h"
#include "preview_system_clipboard.h"
#include "preview_toolbar.h"

ShaulaPoint shaula_preview_canvas_screen_to_image(ShaulaPreviewState *state,
                                                  double x, double y) {
  if (state->zoom <= 0.0)
    return (ShaulaPoint){0, 0};
  return (ShaulaPoint){(x - state->pan_x) / state->zoom,
                       (y - state->pan_y) / state->zoom};
}

ShaulaPoint shaula_preview_canvas_image_to_screen(ShaulaPreviewState *state,
                                                  ShaulaPoint point) {
  return (ShaulaPoint){state->pan_x + point.x * state->zoom,
                       state->pan_y + point.y * state->zoom};
}

static gboolean image_point_is_inside(ShaulaPreviewState *state,
                                      ShaulaPoint point) {
  return point.x >= 0.0 && point.y >= 0.0 &&
         point.x <= shaula_preview_image_width(state) &&
         point.y <= shaula_preview_image_height(state);
}

static ShaulaPoint clamped_image_point(ShaulaPreviewState *state,
                                       ShaulaPoint point) {
  return shaula_point_clamped(point, shaula_preview_image_width(state),
                              shaula_preview_image_height(state));
}

static const char *cursor_name_for_tool(ShaulaTool tool) {
  switch (tool) {
  case SHAULA_TOOL_SELECT:
    return "default";
  case SHAULA_TOOL_HAND:
    return "grab";
  case SHAULA_TOOL_TEXT:
    return "text";
  case SHAULA_TOOL_ERASER:
    return "none";
  case SHAULA_TOOL_CROP:
  case SHAULA_TOOL_ARROW:
  case SHAULA_TOOL_LINE:
  case SHAULA_TOOL_MEASURE:
  case SHAULA_TOOL_RECTANGLE:
  case SHAULA_TOOL_HIGHLIGHT:
  case SHAULA_TOOL_PEN:
  case SHAULA_TOOL_SPOTLIGHT:
    return "crosshair";
  case SHAULA_TOOL_COUNT:
    return "default";
  }
  return "default";
}

static gboolean focus_is_editable_text(ShaulaPreviewState *state,
                                       GtkWidget *focus) {
  if (focus == NULL)
    return FALSE;
  return GTK_IS_EDITABLE(focus) || GTK_IS_TEXT_VIEW(focus) ||
         focus == state->text_entry ||
         (state->text_entry != NULL &&
          gtk_widget_is_ancestor(focus, state->text_entry));
}

static gboolean is_space_key(guint keyval) {
  return keyval == GDK_KEY_space || keyval == GDK_KEY_KP_Space;
}

static void restore_space_pan_tool(ShaulaPreviewState *state) {
  if (state == NULL || !state->space_pan_active)
    return;
  ShaulaTool previous = state->previous_tool_before_space_pan;
  state->space_pan_active = FALSE;
  state->space_pan_restore_pending = FALSE;
  if (previous != SHAULA_TOOL_HAND && state->active_tool == SHAULA_TOOL_HAND) {
    state->active_tool = previous;
    shaula_preview_toolbar_update_tool_state(state);
    if (state->area != NULL && state->operation != SHAULA_OPERATION_PAN)
      gtk_widget_set_cursor_from_name(state->area,
                                      cursor_name_for_tool(state->active_tool));
  }
}

static gboolean begin_space_pan_tool(ShaulaPreviewState *state,
                                     GdkModifierType modifiers) {
  if (state == NULL || state->space_pan_active)
    return TRUE;
  if ((modifiers & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK)) != 0)
    return FALSE;

  if (state->active_tool == SHAULA_TOOL_ERASER &&
      state->operation == SHAULA_OPERATION_ERASE_ANNOTATIONS) {
    shaula_preview_commit_eraser_pending(state);
    state->operation = SHAULA_OPERATION_NONE;
    state->eraser_drag_active = FALSE;
    shaula_preview_canvas_eraser_start_tail_fade(state);
  }

  state->previous_tool_before_space_pan = state->active_tool;
  state->space_pan_active = TRUE;
  state->space_pan_restore_pending = FALSE;
  if (state->operation == SHAULA_OPERATION_NONE &&
      state->active_tool != SHAULA_TOOL_HAND) {
    state->active_tool = SHAULA_TOOL_HAND;
    shaula_preview_toolbar_update_tool_state(state);
    if (state->area != NULL)
      gtk_widget_set_cursor_from_name(state->area, "grab");
  }
  return TRUE;
}

static gboolean spotlight_debug_enabled(void) {
  const char *value = g_getenv("SHAULA_DEBUG_SPOTLIGHT");
  return value != NULL && value[0] != '\0' && g_strcmp0(value, "0") != 0;
}

static void debug_spotlight_rect(const char *stage, ShaulaPreviewState *state,
                                 ShaulaRect rect) {
  if (!spotlight_debug_enabled())
    return;
  g_printerr(
      "[DEBUG-spotlight] %s rect=(%.2f,%.2f %.2fx%.2f) "
      "start=(%.2f,%.2f) current=(%.2f,%.2f) pan=(%.2f,%.2f) "
      "zoom=%.4f area=%dx%d image=%dx%d\n",
      stage, rect.x, rect.y, rect.width, rect.height, state->drag_start_image.x,
      state->drag_start_image.y, state->drag_current_image.x,
      state->drag_current_image.y, state->pan_x, state->pan_y, state->zoom,
      state->area != NULL ? gtk_widget_get_width(state->area) : 0,
      state->area != NULL ? gtk_widget_get_height(state->area) : 0,
      shaula_preview_image_width(state), shaula_preview_image_height(state));
}

static gboolean on_scroll(GtkEventControllerScroll *controller, double dx,
                          double dy, gpointer data) {
  (void)controller;
  (void)dx;
  ShaulaPreviewState *state = data;
  if (state->document.image == NULL)
    return TRUE;
  if (state->active_tool == SHAULA_TOOL_MEASURE &&
      state->operation == SHAULA_OPERATION_NONE) {
    int step = dy < 0 ? 4 : -4;
    state->measure_tolerance = CLAMP(state->measure_tolerance + step, 0, 255);
    state->measure_has_live = FALSE;
    shaula_preview_queue_draw(state);
    return TRUE;
  }
  shaula_preview_zoom_by_factor(state, dy < 0 ? 1.12 : 1.0 / 1.12);
  return TRUE;
}

static void on_drag_begin(GtkGestureDrag *gesture, double x, double y,
                          gpointer data) {
  ShaulaPreviewState *state = data;
  if (state->document.image == NULL)
    return;
  state->drag_start_x = x;
  state->drag_start_y = y;
  shaula_preview_gesture_reset(&state->gesture);
  shaula_preview_canvas_update_hover_color(state, x, y);

  if (state->operation == SHAULA_OPERATION_TEXT && state->text_entry != NULL) {
    shaula_preview_commit_text_pending(state);
    return;
  }

  guint button =
      gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(gesture));
  ShaulaPoint image_point = shaula_preview_canvas_screen_to_image(state, x, y);
  gboolean inside = image_point_is_inside(state, image_point);
  ShaulaPoint clamped = clamped_image_point(state, image_point);

  if (button == 2) {
    shaula_preview_gesture_begin_pan(state, x, y);
    gtk_widget_set_cursor_from_name(state->area, "grabbing");
    return;
  }

  if (button != 1)
    return;
  GdkModifierType modifiers =
      gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(gesture));
  gboolean shift = (modifiers & GDK_SHIFT_MASK) != 0;

  switch (state->active_tool) {
  case SHAULA_TOOL_HAND:
    shaula_preview_gesture_begin_pan(state, x, y);
    gtk_widget_set_cursor_from_name(state->area, "grabbing");
    break;
  case SHAULA_TOOL_SELECT: {
    const char *cursor_name = NULL;
    ShaulaPreviewPointerEvent event = {
        .screen_x = x,
        .screen_y = y,
        .button = button,
        .shift = shift,
    };
    (void)shaula_preview_gesture_begin_selection(state, event, &cursor_name);
    if (cursor_name != NULL)
      gtk_widget_set_cursor_from_name(state->area, cursor_name);
    break;
  }
  case SHAULA_TOOL_ERASER: {
    shaula_annotation_editor_clear_selection(state);
    shaula_preview_clear_region_selection(state);
    shaula_preview_clear_eraser_pending(state);
    if (state->eraser_tail_timeout_id != 0) {
      g_source_remove(state->eraser_tail_timeout_id);
      state->eraser_tail_timeout_id = 0;
    }
    if (state->eraser_trail != NULL)
      g_array_set_size(state->eraser_trail, 0);
    state->eraser_tail_fading = FALSE;
    state->eraser_drag_active = TRUE;
    state->eraser_hover_valid = TRUE;
    state->eraser_hover_screen = (ShaulaPoint){x, y};
    state->eraser_last_screen = state->eraser_hover_screen;
    shaula_preview_gesture_begin_operation(
        state, SHAULA_OPERATION_ERASE_ANNOTATIONS,
        shaula_preview_canvas_screen_to_image(state, x, y));
    gint64 now = g_get_monotonic_time();
    shaula_preview_canvas_eraser_add_trail_point(state, x, y, now);
    shaula_preview_canvas_eraser_mark_segment(state, state->eraser_last_screen,
                                              state->eraser_last_screen);
    gtk_widget_set_cursor_from_name(state->area, "none");
    break;
  }
  case SHAULA_TOOL_CROP:
    shaula_preview_gesture_begin_operation(state, SHAULA_OPERATION_CROP,
                                           clamped);
    break;
  case SHAULA_TOOL_ARROW:
  case SHAULA_TOOL_LINE:
    if (inside) {
      shaula_annotation_editor_clear_selection(state);
      shaula_preview_gesture_begin_operation(
          state,
          state->active_tool == SHAULA_TOOL_ARROW ? SHAULA_OPERATION_ARROW
                                                  : SHAULA_OPERATION_LINE,
          clamped);
    }
    break;
  case SHAULA_TOOL_TEXT:
    if (inside) {
      ShaulaAnnotationHit hit = shaula_preview_edit_hit_test(
          state->document.annotations, image_point,
          MAX(4.0, 8.0 / state->zoom));
      if (hit.annotation != NULL &&
          hit.annotation->type == SHAULA_ANNOTATION_TEXT)
        shaula_preview_canvas_begin_text_entry_for_annotation(state,
                                                              hit.annotation);
      else
        shaula_preview_canvas_begin_text_entry(state, clamped, NULL, 0);
    }
    break;
  case SHAULA_TOOL_MEASURE:
    if (inside) {
      if (state->measure_has_live) {
        ShaulaMeasureResult *mr = &state->measure_result;
        ShaulaPoint ms = {(double)mr->left, (double)mr->top};
        ShaulaPoint me = {(double)mr->right + 1.0, (double)mr->bottom + 1.0};
        if (shaula_point_distance(ms, me) >= 3.0) {
          ShaulaAnnotation *annotation = shaula_annotation_new_measure(
              ms, me, state->tool_defaults.measure.color,
              state->tool_defaults.measure.stroke_width);
          annotation->data.measure.rect_width = mr->width;
          annotation->data.measure.rect_height = mr->height;
          shaula_annotation_editor_add_annotation(state, annotation);
        }
      } else {
        shaula_preview_gesture_begin_operation(
            state, SHAULA_OPERATION_MEASURE, clamped);
      }
    }
    break;
  case SHAULA_TOOL_RECTANGLE:
    if (inside)
      shaula_preview_gesture_begin_operation(
          state, SHAULA_OPERATION_RECTANGLE, clamped);
    break;
  case SHAULA_TOOL_HIGHLIGHT:
    if (inside)
      shaula_preview_gesture_begin_operation(
          state, SHAULA_OPERATION_HIGHLIGHT, clamped);
    break;
  case SHAULA_TOOL_PEN:
    if (inside)
      shaula_preview_gesture_begin_operation(state, SHAULA_OPERATION_PEN,
                                             clamped);
    break;
  case SHAULA_TOOL_SPOTLIGHT:
    if (inside) {
      shaula_annotation_editor_clear_selection(state);
      shaula_preview_clear_region_selection(state);
      shaula_preview_gesture_begin_operation(
          state, SHAULA_OPERATION_SPOTLIGHT, clamped);
      debug_spotlight_rect("begin", state,
                           (ShaulaRect){clamped.x, clamped.y, 0.0, 0.0});
    }
    break;
  case SHAULA_TOOL_COUNT:
    break;
  }
  shaula_preview_queue_draw(state);
}

static void on_drag_update(GtkGestureDrag *gesture, double dx, double dy,
                           gpointer data) {
  ShaulaPreviewState *state = data;
  if (state->operation == SHAULA_OPERATION_NONE ||
      state->operation == SHAULA_OPERATION_TEXT)
    return;

  double start_x = state->drag_start_x;
  double start_y = state->drag_start_y;
  if (gesture != NULL)
    (void)gtk_gesture_drag_get_start_point(gesture, &start_x, &start_y);
  double x = start_x + dx;
  double y = start_y + dy;
  ShaulaPreviewOperation operation = state->operation;
  if (operation == SHAULA_OPERATION_ERASE_ANNOTATIONS) {
    ShaulaPoint screen_point = {x, y};
    state->eraser_hover_valid = TRUE;
    state->eraser_hover_screen = screen_point;
    shaula_preview_canvas_eraser_add_trail_point(state, x, y,
                                                 g_get_monotonic_time());
    shaula_preview_canvas_eraser_mark_segment(state, state->eraser_last_screen,
                                              screen_point);
    state->eraser_last_screen = screen_point;
  } else if (shaula_preview_gesture_update(state, x, y, dx, dy) &&
             operation == SHAULA_OPERATION_SPOTLIGHT) {
    ShaulaRect rect = shaula_rect_from_points(state->drag_start_image,
                                              state->drag_current_image);
    debug_spotlight_rect("update", state, rect);
  }
  shaula_preview_queue_draw(state);
}

static void on_motion(GtkEventControllerMotion *controller, double x, double y,
                      gpointer data) {
  (void)controller;
  ShaulaPreviewState *state = data;
  if (state->operation == SHAULA_OPERATION_NONE)
    shaula_preview_canvas_update_hover_color(state, x, y);

  if (state->active_tool == SHAULA_TOOL_ERASER &&
      state->operation == SHAULA_OPERATION_NONE && state->document.image != NULL) {
    gboolean changed = !state->eraser_hover_valid ||
                       fabs(state->eraser_hover_screen.x - x) > 0.25 ||
                       fabs(state->eraser_hover_screen.y - y) > 0.25;
    state->eraser_hover_valid = TRUE;
    state->eraser_hover_screen = (ShaulaPoint){x, y};
    if (state->area != NULL)
      gtk_widget_set_cursor_from_name(state->area, "none");
    if (changed)
      shaula_preview_queue_draw(state);
    return;
  }

  if (state->active_tool == SHAULA_TOOL_SELECT &&
      state->operation == SHAULA_OPERATION_NONE && state->area != NULL &&
      state->document.image != NULL) {
    gtk_widget_set_cursor_from_name(
        state->area,
        shaula_preview_gesture_hover_cursor(state, x, y));
  }

  if (state->active_tool == SHAULA_TOOL_MEASURE &&
      state->operation == SHAULA_OPERATION_NONE && state->document.image != NULL) {
    ShaulaPoint image_point =
        shaula_preview_canvas_screen_to_image(state, x, y);
    int px = 0;
    int py = 0;
    if (shaula_preview_canvas_image_point_to_pixel(state, image_point, &px,
                                                   &py)) {
      ShaulaMeasureResult prev = state->measure_result;
      shaula_measure_detect_edges(
          state->document.image, px, py, state->measure_tolerance,
          state->measure_compare, state->measure_mode,
          state->measure_outer_bounds, &state->measure_result);
      state->measure_has_live = TRUE;
      if (memcmp(&prev, &state->measure_result, sizeof(prev)) != 0)
        shaula_preview_queue_draw(state);
    } else {
      if (state->measure_has_live) {
        state->measure_has_live = FALSE;
        shaula_preview_queue_draw(state);
      }
    }
  }
}

static void on_motion_leave(GtkEventControllerMotion *controller,
                            gpointer data) {
  (void)controller;
  ShaulaPreviewState *state = data;
  if (state->measure_has_live) {
    state->measure_has_live = FALSE;
    state->measure_mode = SHAULA_MEASURE_MODE_AUTO;
    state->measure_outer_bounds = FALSE;
    shaula_preview_queue_draw(state);
  }
  if (state->eraser_hover_valid) {
    state->eraser_hover_valid = FALSE;
    shaula_preview_queue_draw(state);
  }
}

static void on_drag_end(GtkGestureDrag *gesture, double dx, double dy,
                        gpointer data) {
  ShaulaPreviewState *state = data;
  if (state->operation != SHAULA_OPERATION_NONE &&
      state->operation != SHAULA_OPERATION_TEXT) {
    /* Use the final release offset so commit state matches the visible drag
     * endpoint even when GTK coalesces the last motion event.
     */
    on_drag_update(gesture, dx, dy, data);
  }
  ShaulaPreviewOperation completed_operation = state->operation;
  if (completed_operation == SHAULA_OPERATION_ERASE_ANNOTATIONS) {
    shaula_preview_commit_eraser_pending(state);
    state->operation = SHAULA_OPERATION_NONE;
    state->eraser_drag_active = FALSE;
    shaula_preview_canvas_eraser_start_tail_fade(state);
    gtk_widget_set_cursor_from_name(state->area, "none");
  } else if (shaula_preview_gesture_is_selection_operation(
                 completed_operation)) {
    int text_reedit_id = 0;
    (void)shaula_preview_gesture_end_selection(state, &text_reedit_id);
    if (text_reedit_id > 0)
      shaula_preview_canvas_begin_text_entry_for_id(state, text_reedit_id);
    else
      gtk_widget_set_cursor_from_name(state->area,
                                      cursor_name_for_tool(state->active_tool));
  } else if (completed_operation == SHAULA_OPERATION_PAN) {
    state->operation = SHAULA_OPERATION_NONE;
    gtk_widget_set_cursor_from_name(state->area,
                                    cursor_name_for_tool(state->active_tool));
  } else if (completed_operation == SHAULA_OPERATION_SPOTLIGHT) {
    if (state->operation_changed) {
      ShaulaRect rect = shaula_rect_from_points(state->drag_start_image,
                                                state->drag_current_image);
      debug_spotlight_rect("end-commit", state, rect);
      shaula_preview_spotlight_rect(state, rect);
    }
    state->has_region_selection = FALSE;
    state->operation = SHAULA_OPERATION_NONE;
    gtk_widget_set_cursor_from_name(state->area,
                                    cursor_name_for_tool(state->active_tool));
  } else if (completed_operation == SHAULA_OPERATION_CROP) {
    if (!shaula_preview_apply_crop(state))
      shaula_preview_cancel_operation(state);
  } else {
    shaula_preview_canvas_finish_shape_annotation(state);
  }
  if (state->operation != SHAULA_OPERATION_CROP &&
      state->operation != SHAULA_OPERATION_TEXT)
    state->operation = SHAULA_OPERATION_NONE;
  state->operation_changed = FALSE;
  shaula_preview_gesture_reset(&state->gesture);
  if (state->space_pan_restore_pending)
    restore_space_pan_tool(state);
  if (state->draft_pen_points != NULL &&
      state->operation != SHAULA_OPERATION_PEN)
    g_array_set_size(state->draft_pen_points, 0);
  shaula_preview_queue_draw(state);
}

static gboolean on_key(GtkEventControllerKey *controller, guint keyval,
                       guint keycode, GdkModifierType modifiers,
                       gpointer data) {
  (void)controller;
  (void)keycode;
  ShaulaPreviewState *state = data;
  gboolean ctrl = (modifiers & GDK_CONTROL_MASK) != 0;

  GtkWidget *focus = state->window != NULL
                         ? gtk_window_get_focus(GTK_WINDOW(state->window))
                         : NULL;
  /* Keep the draft editor focused while SHAULA_OPERATION_TEXT is active so
   * HUD/toolbar clicks do not strand typing on the canvas shortcut path.
   */
  if (state->operation == SHAULA_OPERATION_TEXT && state->text_entry != NULL) {
    /* Export shortcuts must commit the visible draft before reading the
     * document, even while the hidden text input owns keyboard focus.
     */
    ShaulaPreviewCommand command;
    if (shaula_preview_shortcut_command(keyval, modifiers, &command) &&
        (command == SHAULA_PREVIEW_COMMAND_COPY ||
         command == SHAULA_PREVIEW_COMMAND_SAVE ||
         command == SHAULA_PREVIEW_COMMAND_SAVE_AS))
      return shaula_preview_execute_command(state, command);
    if (keyval == GDK_KEY_Escape) {
      shaula_preview_commit_text_pending(state);
      return TRUE;
    }
    if ((keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter) && ctrl) {
      shaula_preview_commit_text_pending(state);
      return TRUE;
    }
    if (!focus_is_editable_text(state, focus))
      gtk_widget_grab_focus(state->text_entry);
    return FALSE;
  }
  if (focus_is_editable_text(state, focus)) {
    if (keyval == GDK_KEY_Escape && focus == state->text_entry) {
      shaula_preview_commit_text_pending(state);
      return TRUE;
    }
    return FALSE;
  }
  if (is_space_key(keyval))
    return begin_space_pan_tool(state, modifiers);
  if (keyval == GDK_KEY_Escape) {
    if (state->active_tool == SHAULA_TOOL_ERASER) {
      shaula_preview_cancel_eraser_gesture(state);
      state->active_tool = SHAULA_TOOL_SELECT;
      state->eraser_hover_valid = FALSE;
      shaula_preview_toolbar_update_tool_state(state);
      if (state->area != NULL)
        gtk_widget_set_cursor_from_name(state->area, "default");
      return TRUE;
    }
    if (state->operation != SHAULA_OPERATION_NONE || state->has_crop_draft) {
      shaula_preview_cancel_operation(state);
      return TRUE;
    }
    if (state->measure_has_live) {
      state->measure_has_live = FALSE;
      state->measure_mode = SHAULA_MEASURE_MODE_AUTO;
      state->measure_outer_bounds = FALSE;
      shaula_preview_queue_draw(state);
      return TRUE;
    }
    if (shaula_annotation_editor_has_selection(state)) {
      shaula_annotation_editor_clear_selection(state);
      return TRUE;
    }
    if (state->last_action == NULL)
      state->last_action = "close";
    shaula_system_clipboard_paste_cancel(state);
    if (state->app != NULL)
      g_application_quit(G_APPLICATION(state->app));
    return TRUE;
  }
  if (keyval == GDK_KEY_q && !ctrl) {
    if (state->last_action == NULL)
      state->last_action = "close";
    shaula_system_clipboard_paste_cancel(state);
    if (state->app != NULL)
      g_application_quit(G_APPLICATION(state->app));
    return TRUE;
  }
  if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter) {
    if (state->has_crop_draft) {
      shaula_preview_apply_crop(state);
      return TRUE;
    }
    if (state->operation != SHAULA_OPERATION_NONE)
      return FALSE;
    shaula_preview_execute_command(state, SHAULA_PREVIEW_COMMAND_DONE);
    return TRUE;
  }

  gboolean shift = (modifiers & GDK_SHIFT_MASK) != 0;
  if (state->active_tool == SHAULA_TOOL_MEASURE &&
      state->operation == SHAULA_OPERATION_NONE) {
    if (keyval == GDK_KEY_Left || keyval == GDK_KEY_Right) {
      state->measure_mode = SHAULA_MEASURE_MODE_HORIZONTAL;
      state->measure_outer_bounds = shift;
      shaula_preview_queue_draw(state);
      return TRUE;
    }
    if (keyval == GDK_KEY_Up || keyval == GDK_KEY_Down) {
      state->measure_mode = SHAULA_MEASURE_MODE_VERTICAL;
      state->measure_outer_bounds = shift;
      shaula_preview_queue_draw(state);
      return TRUE;
    }
    if (keyval == GDK_KEY_Tab) {
      state->measure_mode = SHAULA_MEASURE_MODE_AUTO;
      state->measure_outer_bounds = FALSE;
      shaula_preview_queue_draw(state);
      return TRUE;
    }
  }

  ShaulaPreviewCommand command;
  if (shaula_preview_shortcut_command(keyval, modifiers, &command)) {
    if (command == SHAULA_PREVIEW_COMMAND_COPY_HOVER_COLOR)
      shaula_preview_canvas_update_hover_color_from_pointer(state);
    gboolean executed = shaula_preview_execute_command(state, command);
    return executed || command == SHAULA_PREVIEW_COMMAND_COPY_HOVER_COLOR;
  }

  if (!ctrl && (keyval == GDK_KEY_plus || keyval == GDK_KEY_equal)) {
    shaula_preview_execute_command(state, SHAULA_PREVIEW_COMMAND_ZOOM_IN);
    return TRUE;
  }
  if (!ctrl && keyval == GDK_KEY_minus) {
    shaula_preview_execute_command(state, SHAULA_PREVIEW_COMMAND_ZOOM_OUT);
    return TRUE;
  }
  return FALSE;
}

static void on_key_released(GtkEventControllerKey *controller, guint keyval,
                            guint keycode, GdkModifierType modifiers,
                            gpointer data) {
  (void)controller;
  (void)keycode;
  (void)modifiers;
  ShaulaPreviewState *state = data;
  if (!is_space_key(keyval) || !state->space_pan_active)
    return;
  if (state->operation == SHAULA_OPERATION_PAN) {
    state->space_pan_restore_pending = TRUE;
    return;
  }
  restore_space_pan_tool(state);
}

static gboolean on_copy_hover_color_shortcut(GtkWidget *widget, GVariant *args,
                                             gpointer data) {
  (void)widget;
  (void)args;
  ShaulaPreviewState *state = data;
  GtkWidget *focus = state->window != NULL
                         ? gtk_window_get_focus(GTK_WINDOW(state->window))
                         : NULL;
  if (focus_is_editable_text(state, focus))
    return FALSE;

  ShaulaPreviewCommand command;
  if (!shaula_preview_shortcut_command(GDK_KEY_Tab, 0, &command))
    return FALSE;
  shaula_preview_canvas_update_hover_color_from_pointer(state);
  gboolean executed = shaula_preview_execute_command(state, command);
  return executed || command == SHAULA_PREVIEW_COMMAND_COPY_HOVER_COLOR;
}

static void on_map(GtkWidget *widget, gpointer data) {
  (void)widget;
  ShaulaPreviewState *state = data;
  shaula_preview_update_theme_state(state);
  shaula_preview_update_zoom_label(state);
}

GtkWidget *shaula_preview_canvas_build(ShaulaPreviewState *state) {
  GtkWidget *overlay = gtk_overlay_new();
  GtkWidget *area = gtk_drawing_area_new();
  state->canvas_overlay = overlay;
  state->area = area;

  gtk_widget_set_focusable(area, TRUE);
  gtk_widget_set_hexpand(area, TRUE);
  gtk_widget_set_vexpand(area, TRUE);
  gtk_widget_set_cursor_from_name(area, "default");
  gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area),
                                 shaula_preview_canvas_draw, state, NULL);
  gtk_overlay_set_child(GTK_OVERLAY(overlay), area);
  gtk_overlay_add_overlay(GTK_OVERLAY(overlay),
                          shaula_preview_select_properties_panel_build(state));
  gtk_overlay_add_overlay(GTK_OVERLAY(overlay),
                          shaula_preview_properties_panel_build(state));
  gtk_overlay_add_overlay(GTK_OVERLAY(overlay),
                          shaula_preview_arrow_properties_panel_build(state));
  gtk_overlay_add_overlay(
      GTK_OVERLAY(overlay),
      shaula_preview_rectangle_properties_panel_build(state));
  gtk_overlay_add_overlay(GTK_OVERLAY(overlay),
                          shaula_preview_pen_properties_panel_build(state));
  gtk_overlay_add_overlay(
      GTK_OVERLAY(overlay),
      shaula_preview_highlight_properties_panel_build(state));
  gtk_overlay_add_overlay(GTK_OVERLAY(overlay),
                          shaula_preview_text_properties_panel_build(state));
  gtk_overlay_add_overlay(GTK_OVERLAY(overlay),
                          shaula_preview_measure_properties_panel_build(state));
  gtk_overlay_add_overlay(GTK_OVERLAY(overlay),
                          shaula_preview_eraser_properties_panel_build(state));

  GtkGesture *drag = gtk_gesture_drag_new();
  gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(drag), 0);
  g_signal_connect(drag, "drag-begin", G_CALLBACK(on_drag_begin), state);
  g_signal_connect(drag, "drag-update", G_CALLBACK(on_drag_update), state);
  g_signal_connect(drag, "drag-end", G_CALLBACK(on_drag_end), state);
  gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(drag));

  GtkEventController *scroll =
      gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
  g_signal_connect(scroll, "scroll", G_CALLBACK(on_scroll), state);
  gtk_widget_add_controller(area, scroll);

  GtkEventController *motion = gtk_event_controller_motion_new();
  g_signal_connect(motion, "motion", G_CALLBACK(on_motion), state);
  g_signal_connect(motion, "leave", G_CALLBACK(on_motion_leave), state);
  gtk_widget_add_controller(area, motion);

  GtkEventController *keys = gtk_event_controller_key_new();
  gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
  g_signal_connect(keys, "key-pressed", G_CALLBACK(on_key), state);
  g_signal_connect(keys, "key-released", G_CALLBACK(on_key_released), state);
  gtk_widget_add_controller(state->window, keys);

  GtkEventController *shortcut_controller = gtk_shortcut_controller_new();
  gtk_shortcut_controller_set_scope(
      GTK_SHORTCUT_CONTROLLER(shortcut_controller), GTK_SHORTCUT_SCOPE_GLOBAL);
  gtk_shortcut_controller_add_shortcut(
      GTK_SHORTCUT_CONTROLLER(shortcut_controller),
      gtk_shortcut_new(
          gtk_keyval_trigger_new(GDK_KEY_Tab, 0),
          gtk_callback_action_new(on_copy_hover_color_shortcut, state, NULL)));
  gtk_widget_add_controller(state->window, shortcut_controller);

  g_signal_connect(state->window, "map", G_CALLBACK(on_map), state);

  return overlay;
}

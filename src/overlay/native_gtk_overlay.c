/* Overlay helper lifecycle: launch options, layer-shell window, input routing,
 * and the single JSON outcome on stdout. Painting lives in overlay_render.c and
 * toolbar widgets in overlay_toolbar.c.
 */
#include "overlay_ui.h"

#include <gtk4-layer-shell.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

int shaula_native_gtk_overlay_run(void);

static GdkMonitor *monitor_for_output(ShaulaOverlayState *state) {
  const char *name = state->launch.output_name;
  GdkDisplay *display = gdk_display_get_default();
  if (display == NULL)
    return NULL;
  GListModel *monitors = gdk_display_get_monitors(display);
  guint count = g_list_model_get_n_items(monitors);
  for (guint i = 0; i < count; i += 1) {
    GObject *object = g_list_model_get_item(monitors, i);
    if (object == NULL)
      continue;
    GdkMonitor *monitor = GDK_MONITOR(object);
    const char *connector = gdk_monitor_get_connector(monitor);
    if (count == 1 || (name != NULL && g_strcmp0(connector, name) == 0))
      return monitor;
    g_object_unref(object);
  }
  /* Compositors without a focus probe pass no name and pick the output
   * themselves; it is known once the surface is mapped. */
  GdkSurface *surface = state->window != NULL
                            ? gtk_native_get_surface(GTK_NATIVE(state->window))
                            : NULL;
  GdkMonitor *mapped = surface != NULL
                           ? gdk_display_get_monitor_at_surface(display, surface)
                           : NULL;
  return mapped != NULL ? g_object_ref(mapped) : NULL;
}

static ShaulaPoint initial_surface_size(ShaulaOverlayState *state) {
  GdkMonitor *monitor = monitor_for_output(state);
  if (monitor != NULL) {
    GdkRectangle rect;
    gdk_monitor_get_geometry(monitor, &rect);
    g_object_unref(monitor);
    return (ShaulaPoint){.x = MAX(1, rect.width), .y = MAX(1, rect.height)};
  }
  return (ShaulaPoint){.x = 1920, .y = 1080};
}

static void emit_overlay_error(const char *message) {
  ShaulaOverlayOutcome outcome;
  shaula_overlay_outcome_init(&outcome);
  shaula_overlay_outcome_set_error(&outcome, "ERR_OVERLAY_UNAVAILABLE",
                                   message);
  g_autofree char *json = shaula_overlay_outcome_json_new(&outcome);
  printf("%s\n", json);
  fflush(stdout);
  shaula_overlay_outcome_clear(&outcome);
}

static void clear_overlay_state(ShaulaOverlayState *state) {
  shaula_overlay_ui_clear_background_surface(state);
  g_clear_object(&state->background);
  g_clear_pointer(&state->selection_session,
                  shaula_overlay_selection_session_free);
  shaula_overlay_launch_clear(&state->launch);
}

gboolean shaula_overlay_ui_capture_on_release(ShaulaOverlayState *state) {
  return state->interaction_mode == INTERACTION_QUICK;
}

/* Runtime boundary: selection is edited in output-local surface coordinates,
 * but helper JSON must emit compositor-layout coordinates for grim `-g`. It is
 * resolved per outcome because the output can be unknown until the map.
 */
static ShaulaPoint current_output_origin(ShaulaOverlayState *state) {
  GdkMonitor *monitor = monitor_for_output(state);
  if (monitor != NULL) {
    GdkRectangle rect;
    gdk_monitor_get_geometry(monitor, &rect);
    g_object_unref(monitor);
    return (ShaulaPoint){.x = rect.x, .y = rect.y};
  }
  return (ShaulaPoint){.x = 0, .y = 0};
}

static void prefer_fast_overlay_renderer(void) {
  /* The overlay draws its critical first frame with Cairo and simple GTK
   * widgets. Prefer GTK's Cairo renderer to avoid GL/Vulkan startup before
   * the layer-shell surface is visible, while preserving explicit user
   * overrides for renderer debugging.
   */
  if (g_getenv("GSK_RENDERER") == NULL) {
    g_setenv("GSK_RENDERER", "cairo", FALSE);
  }
}

ShaulaPoint shaula_overlay_ui_output_size(ShaulaOverlayState *state) {
  if (state->area != NULL) {
    int width = gtk_widget_get_width(state->area);
    int height = gtk_widget_get_height(state->area);
    if (width > 1 && height > 1) {
      return (ShaulaPoint){.x = width, .y = height};
    }
  }
  return initial_surface_size(state);
}

void shaula_overlay_ui_sync_selection_view(ShaulaOverlayState *state) {
  state->selection_view =
      *shaula_overlay_selection_session_view(state->selection_session);
}

void shaula_overlay_ui_sync_selection_bounds(ShaulaOverlayState *state) {
  shaula_overlay_selection_session_set_bounds(
      state->selection_session, shaula_overlay_ui_output_size(state));
  shaula_overlay_ui_sync_selection_view(state);
}

void shaula_overlay_ui_queue_draw(ShaulaOverlayState *state) {
  if (state->area != NULL)
    gtk_widget_queue_draw(state->area);
}

static const char *cursor_name(ShaulaOverlayCursor shape) {
  switch (shape) {
  case SHAULA_OVERLAY_CURSOR_CROSSHAIR:
    return "crosshair";
  case SHAULA_OVERLAY_CURSOR_GRAB:
    return "grab";
  case SHAULA_OVERLAY_CURSOR_GRABBING:
    return "grabbing";
  case SHAULA_OVERLAY_CURSOR_RESIZE_EW:
    return "ew-resize";
  case SHAULA_OVERLAY_CURSOR_RESIZE_NS:
    return "ns-resize";
  case SHAULA_OVERLAY_CURSOR_RESIZE_NWSE:
    return "nwse-resize";
  case SHAULA_OVERLAY_CURSOR_RESIZE_NESW:
    return "nesw-resize";
  case SHAULA_OVERLAY_CURSOR_DEFAULT:
  default:
    return NULL;
  }
}

static void apply_cursor(ShaulaOverlayState *state, ShaulaOverlayCursor shape) {
  if (state->area == NULL || state->cursor_shape == shape)
    return;
  gtk_widget_set_cursor_from_name(state->area, cursor_name(shape));
  state->cursor_shape = shape;
}

static void confirm_with_action(ShaulaOverlayState *state, const char *action) {
  if (!state->selection_view.confirmable)
    return;
  ShaulaRect selection = state->selection_view.selection;
  const char *aspect =
      state->selection_view.has_aspect ? state->aspect_output_label : "Free";
  ShaulaPoint bounds = shaula_overlay_ui_output_size(state);
  ShaulaPoint origin = current_output_origin(state);
  ShaulaOverlayAction outcome_action = SHAULA_OVERLAY_ACTION_CAPTURE;
  if (g_str_equal(action, "copy"))
    outcome_action = SHAULA_OVERLAY_ACTION_COPY;
  else if (g_str_equal(action, "save"))
    outcome_action = SHAULA_OVERLAY_ACTION_SAVE;
  ShaulaOverlayOutcome outcome;
  shaula_overlay_outcome_init(&outcome);
  shaula_overlay_outcome_set_success(
      &outcome, outcome_action, aspect,
      (ShaulaRect){.x = selection.x + origin.x,
                   .y = selection.y + origin.y,
                   .width = selection.width,
                   .height = selection.height},
      selection,
      (ShaulaRect){.x = origin.x,
                   .y = origin.y,
                   .width = bounds.x,
                   .height = bounds.y},
      state->launch.output_name);
  g_autofree char *json = shaula_overlay_outcome_json_new(&outcome);
  printf("%s\n", json);
  shaula_overlay_outcome_clear(&outcome);
  fflush(stdout);
  if (state->main_loop != NULL)
    g_main_loop_quit(state->main_loop);
}

void shaula_overlay_ui_confirm(ShaulaOverlayState *state) {
  confirm_with_action(state, "capture");
}

static void copy_now(ShaulaOverlayState *state) {
  confirm_with_action(state, "copy");
}

static void save_now(ShaulaOverlayState *state) {
  confirm_with_action(state, "save");
}

void shaula_overlay_ui_cancel(ShaulaOverlayState *state) {
  ShaulaOverlayOutcome outcome;
  shaula_overlay_outcome_init(&outcome);
  if (state->selection_view.confirmable) {
    ShaulaRect selection = state->selection_view.selection;
    ShaulaPoint origin = current_output_origin(state);
    ShaulaRect global = {.x = selection.x + origin.x,
                         .y = selection.y + origin.y,
                         .width = selection.width,
                         .height = selection.height};
    shaula_overlay_outcome_set_cancel(&outcome, &global);
  } else {
    shaula_overlay_outcome_set_cancel(&outcome, NULL);
  }
  g_autofree char *json = shaula_overlay_outcome_json_new(&outcome);
  printf("%s\n", json);
  shaula_overlay_outcome_clear(&outcome);
  fflush(stdout);
  if (state->main_loop != NULL)
    g_main_loop_quit(state->main_loop);
}

static void on_drag_begin(GtkGestureDrag *gesture, double x, double y,
                          gpointer data) {
  (void)gesture;
  ShaulaOverlayState *state = data;
  shaula_overlay_ui_sync_selection_bounds(state);
  shaula_overlay_selection_session_begin(
      state->selection_session, (ShaulaPoint){.x = (int)x, .y = (int)y},
      !shaula_overlay_ui_capture_on_release(state) &&
          state->suppress_pointer_drag);
  shaula_overlay_ui_sync_selection_view(state);
  apply_cursor(state, state->selection_view.cursor);
  shaula_overlay_ui_queue_draw(state);
}

static void on_drag_update(GtkGestureDrag *gesture, double dx, double dy,
                           gpointer data) {
  (void)gesture;
  ShaulaOverlayState *state = data;
  shaula_overlay_ui_sync_selection_bounds(state);
  (void)shaula_overlay_selection_session_update(
      state->selection_session, (int)dx, (int)dy);
  shaula_overlay_ui_sync_selection_view(state);
  apply_cursor(state, state->selection_view.cursor);
  shaula_overlay_ui_update_toolbar(state);
  shaula_overlay_ui_queue_draw(state);
}

static void on_drag_end(GtkGestureDrag *gesture, double dx, double dy,
                        gpointer data) {
  (void)gesture;
  ShaulaOverlayState *state = data;
  shaula_overlay_ui_sync_selection_bounds(state);
  gboolean should_confirm = shaula_overlay_selection_session_end(
      state->selection_session, (int)dx, (int)dy,
      shaula_overlay_ui_capture_on_release(state));
  state->suppress_pointer_drag = FALSE;
  shaula_overlay_ui_sync_selection_view(state);
  apply_cursor(state, state->selection_view.cursor);
  shaula_overlay_ui_update_toolbar(state);
  shaula_overlay_ui_queue_draw(state);
  if (should_confirm)
    shaula_overlay_ui_confirm(state);
}

static void on_motion(GtkEventControllerMotion *controller, double x, double y,
                      gpointer data) {
  (void)controller;
  ShaulaOverlayState *state = data;
  gboolean changed = shaula_overlay_selection_session_motion(
      state->selection_session, (ShaulaPoint){.x = (int)x, .y = (int)y});
  shaula_overlay_ui_sync_selection_view(state);
  if (changed)
    shaula_overlay_ui_queue_draw(state);
  apply_cursor(state, state->selection_view.cursor);
}

static void on_motion_enter(GtkEventControllerMotion *controller, double x,
                            double y, gpointer data) {
  on_motion(controller, x, y, data);
}

static void on_motion_leave(GtkEventControllerMotion *controller,
                            gpointer data) {
  (void)controller;
  ShaulaOverlayState *state = data;
  shaula_overlay_selection_session_leave(state->selection_session);
  shaula_overlay_ui_sync_selection_view(state);
  apply_cursor(state, state->selection_view.cursor);
  shaula_overlay_ui_queue_draw(state);
}

static void on_click(GtkGestureClick *gesture, int n_press, double x, double y,
                     gpointer data) {
  (void)gesture;
  (void)n_press;
  ShaulaOverlayState *state = data;
  (void)x;
  (void)y;

  if (shaula_overlay_ui_capture_on_release(state)) {
    state->suppress_pointer_drag = FALSE;
    return;
  }
}

static void on_click_released(GtkGestureClick *gesture, int n_press, double x,
                              double y, gpointer data) {
  (void)gesture;
  (void)n_press;
  (void)x;
  (void)y;
  ShaulaOverlayState *state = data;
  state->suppress_pointer_drag = FALSE;
}

static gboolean on_key(GtkEventControllerKey *controller, guint keyval,
                       guint keycode, GdkModifierType modifiers,
                       gpointer data) {
  (void)controller;
  (void)keycode;
  ShaulaOverlayState *state = data;
  if (keyval == GDK_KEY_Escape) {
    if (state->aspect_popover != NULL &&
        gtk_widget_get_visible(state->aspect_popover)) {
      gtk_popover_popdown(GTK_POPOVER(state->aspect_popover));
      return TRUE;
    }
    shaula_overlay_ui_cancel(state);
    return TRUE;
  }
  if ((modifiers & GDK_CONTROL_MASK) != 0 &&
      (keyval == GDK_KEY_c || keyval == GDK_KEY_C)) {
    copy_now(state);
    return TRUE;
  }
  if ((modifiers & GDK_CONTROL_MASK) != 0 &&
      (keyval == GDK_KEY_s || keyval == GDK_KEY_S)) {
    save_now(state);
    return TRUE;
  }
  if (keyval == GDK_KEY_BackSpace || keyval == GDK_KEY_n ||
      keyval == GDK_KEY_N || keyval == GDK_KEY_q) {
    shaula_overlay_ui_cancel(state);
    return TRUE;
  }
  if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter ||
      keyval == GDK_KEY_y || keyval == GDK_KEY_Y) {
    if (state->aspect_popover != NULL &&
        gtk_widget_get_visible(state->aspect_popover)) {
      gtk_popover_popdown(GTK_POPOVER(state->aspect_popover));
    }
    shaula_overlay_ui_confirm(state);
    return TRUE;
  }

  int dx = 0;
  int dy = 0;
  if (keyval == GDK_KEY_Left)
    dx = -1;
  if (keyval == GDK_KEY_Right)
    dx = 1;
  if (keyval == GDK_KEY_Up)
    dy = -1;
  if (keyval == GDK_KEY_Down)
    dy = 1;
  if ((dx != 0 || dy != 0) && state->selection_view.has_selection) {
    shaula_overlay_ui_sync_selection_bounds(state);
    int step = (modifiers & GDK_SHIFT_MASK) != 0 ? 10 : 1;
    if (shaula_overlay_selection_session_nudge(
            state->selection_session, dx, dy, step)) {
      shaula_overlay_ui_sync_selection_view(state);
      shaula_overlay_ui_update_toolbar(state);
      shaula_overlay_ui_queue_draw(state);
    }
    return TRUE;
  }
  return FALSE;
}

static void load_interaction_mode(ShaulaOverlayState *state) {
  if (state->launch.interaction == SHAULA_OVERLAY_INTERACTION_AREA) {
    state->interaction_mode = INTERACTION_AREA;
  } else {
    state->interaction_mode = INTERACTION_QUICK;
  }
}

static void load_background(ShaulaOverlayState *state) {
  const char *path = state->launch.background_path;
  if (path == NULL || path[0] == '\0')
    return;
  state->background = gdk_pixbuf_new_from_file(path, NULL);
}

static void load_initial_geometry(ShaulaOverlayState *state) {
  if (!state->launch.has_initial_geometry)
    return;
  ShaulaRect initial = state->launch.initial_geometry;

  ShaulaRect rect;
  ShaulaPoint bounds = initial_surface_size(state);
  if (state->launch.initial_geometry_legacy) {
    if (initial.x < 0 || initial.y < 0 || initial.width > bounds.x ||
        initial.height > bounds.y || initial.x > bounds.x - initial.width ||
        initial.y > bounds.y - initial.height) {
      return;
    }
  }
  if (!clamp_selection_preserve_size(
          initial, bounds, &rect)) {
    return;
  }

  shaula_overlay_selection_session_set_bounds(state->selection_session, bounds);
  if (shaula_overlay_selection_session_set_selection(
          state->selection_session, rect, TRUE)) {
    shaula_overlay_ui_sync_selection_view(state);
    shaula_overlay_ui_update_toolbar(state);
  }
}

static void ensure_default_area_selection(ShaulaOverlayState *state,
                                          ShaulaPoint bounds) {
  if (state->selection_view.has_selection ||
      state->interaction_mode != INTERACTION_AREA)
    return;

  int margin_x = MAX(16, bounds.x / 5);
  int margin_y = MAX(16, bounds.y / 5);
  int width = MAX(1, bounds.x - margin_x * 2);
  int height = MAX(1, bounds.y - margin_y * 2);
  if (width < 320 && bounds.x > 340)
    width = 320;
  if (height < 180 && bounds.y > 200)
    height = 180;
  width = MIN(width, bounds.x - 2 * MIN(16, bounds.x / 10));
  height = MIN(height, bounds.y - 2 * MIN(16, bounds.y / 10));

  ShaulaRect rect = {
      .x = (bounds.x - width) / 2,
      .y = (bounds.y - height) / 2,
      .width = width,
      .height = height,
  };
  shaula_overlay_selection_session_set_bounds(state->selection_session, bounds);
  if (shaula_overlay_selection_session_set_selection(
          state->selection_session, rect, FALSE)) {
    shaula_overlay_ui_sync_selection_view(state);
    shaula_overlay_ui_update_toolbar(state);
  }
}

static gboolean on_close_request(GtkWindow *window, gpointer data) {
  (void)window;
  ShaulaOverlayState *state = data;
  shaula_overlay_ui_cancel(state);
  return TRUE;
}

static void setup_overlay_window(ShaulaOverlayState *state) {
  GtkWidget *window = gtk_window_new();
  state->window = window;

  gtk_window_set_title(GTK_WINDOW(window), "shaula-overlay");
  gtk_window_set_decorated(GTK_WINDOW(window), FALSE);
  gtk_window_set_resizable(GTK_WINDOW(window), FALSE);
  gtk_widget_add_css_class(window, "shaula-overlay-window");
  g_signal_connect(window, "close-request", G_CALLBACK(on_close_request),
                   state);

  gtk_layer_init_for_window(GTK_WINDOW(window));
  gtk_layer_set_namespace(GTK_WINDOW(window), "shaula-overlay");
  gtk_layer_set_layer(GTK_WINDOW(window), GTK_LAYER_SHELL_LAYER_OVERLAY);
  GdkMonitor *monitor = monitor_for_output(state);
  if (monitor != NULL) {
    gtk_layer_set_monitor(GTK_WINDOW(window), monitor);
    g_object_unref(monitor);
  }
  gtk_layer_set_keyboard_mode(GTK_WINDOW(window),
                              GTK_LAYER_SHELL_KEYBOARD_MODE_EXCLUSIVE);
  gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_TOP, TRUE);
  gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
  gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_LEFT, TRUE);
  gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_RIGHT, TRUE);
  gtk_layer_set_exclusive_zone(GTK_WINDOW(window), -1);

  ShaulaPoint size = initial_surface_size(state);
  shaula_overlay_selection_session_set_bounds(state->selection_session, size);
  shaula_overlay_ui_sync_selection_view(state);
  gtk_window_set_default_size(GTK_WINDOW(window), size.x, size.y);

  GtkWidget *area = gtk_drawing_area_new();
  state->area = area;
  gtk_widget_add_css_class(area, "shaula-overlay-area");
  gtk_widget_set_focusable(area, TRUE);
  gtk_widget_set_hexpand(area, TRUE);
  gtk_widget_set_vexpand(area, TRUE);
  gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(area), size.x);
  gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(area), size.y);
  gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), shaula_overlay_ui_draw,
                                 state, NULL);

  /* Use GtkOverlay so the GTK widget toolbar floats above the Cairo
   * drawing area without adding a fullscreen event target over the canvas.
   */
  GtkWidget *overlay = gtk_overlay_new();
  gtk_overlay_set_child(GTK_OVERLAY(overlay), area);
  state->overlay_container = overlay;

  if (!shaula_overlay_ui_capture_on_release(state)) {
    GtkWidget *toolbar_widget = shaula_overlay_ui_build_toolbar(state);
    gtk_widget_set_halign(toolbar_widget, GTK_ALIGN_START);
    gtk_widget_set_valign(toolbar_widget, GTK_ALIGN_START);
    gtk_widget_set_can_target(toolbar_widget, TRUE);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), toolbar_widget);
  }

  gtk_window_set_child(GTK_WINDOW(window), overlay);

  load_initial_geometry(state);
  ensure_default_area_selection(state, size);
  shaula_overlay_ui_reposition_toolbar(state);

  GtkGesture *drag = gtk_gesture_drag_new();
  g_signal_connect(drag, "drag-begin", G_CALLBACK(on_drag_begin), state);
  g_signal_connect(drag, "drag-update", G_CALLBACK(on_drag_update), state);
  g_signal_connect(drag, "drag-end", G_CALLBACK(on_drag_end), state);
  gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(drag));

  GtkGesture *click = gtk_gesture_click_new();
  g_signal_connect(click, "pressed", G_CALLBACK(on_click), state);
  g_signal_connect(click, "released", G_CALLBACK(on_click_released), state);
  gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(click));

  GtkEventController *motion = gtk_event_controller_motion_new();
  g_signal_connect(motion, "motion", G_CALLBACK(on_motion), state);
  g_signal_connect(motion, "enter", G_CALLBACK(on_motion_enter), state);
  g_signal_connect(motion, "leave", G_CALLBACK(on_motion_leave), state);
  gtk_widget_add_controller(area, motion);

  GtkEventController *keys = gtk_event_controller_key_new();
  gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
  g_signal_connect(keys, "key-pressed", G_CALLBACK(on_key), state);
  gtk_widget_add_controller(window, keys);

  gtk_window_present(GTK_WINDOW(window));
  gtk_widget_grab_focus(area);

  /* Debug: emit overlay-ready timestamp so the parent can measure
     CLI-to-UI-visible latency. Gated by SHAULA_DEBUG_OVERLAY_LATENCY
     so it never ships active in production. */
  if (getenv("SHAULA_DEBUG_OVERLAY_LATENCY") != NULL) {
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) == 0) {
      long long ms = (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
      fprintf(stderr, "SHAULA_OVERLAY_READY_TS=%lld\n", ms);
      fflush(stderr);
    }
  }
}

int shaula_native_gtk_overlay_run(void) {
  if (getenv("SHAULA_OVERLAY_HELPER_FORCE_UNAVAILABLE") != NULL) {
    emit_overlay_error("forced unavailable");
    return 36;
  }
  if (getenv("SHAULA_OVERLAY_HELPER_FORCE_TIMEOUT") != NULL) {
    sleep(10);
    return 37;
  }
  if (getenv("SHAULA_OVERLAY_HELPER_PROBE") != NULL) {
    gtk_init();
    if (gtk_layer_is_supported()) {
      printf("{\"status\":\"ok\",\"action\":\"cancel\",\"geometry\":null,"
             "\"error\":null}\n");
      fflush(stdout);
      return 0;
    }
    emit_overlay_error(
        "gtk4-layer-shell is not supported by this compositor");
    return 36;
  }

  prefer_fast_overlay_renderer();
  gtk_init();
  /* The window is never destroyed, so this must stay valid until the loop ends;
   * no GTK callback can run after that.
   */
  ShaulaOverlayState overlay = {0};
  ShaulaOverlayState *state = &overlay;
  shaula_overlay_launch_init(&state->launch);
  shaula_overlay_launch_load_environment(&state->launch);
  state->toolbar = (ShaulaPoint){.x = PADDING, .y = PADDING};
  state->has_toolbar = TRUE;
  state->cursor_shape = SHAULA_OVERLAY_CURSOR_DEFAULT;
  state->selection_session =
      shaula_overlay_selection_session_new(initial_surface_size(state));
  if (state->selection_session == NULL) {
    emit_overlay_error("overlay selection session could not be created");
    clear_overlay_state(state);
    return 36;
  }
  shaula_overlay_ui_sync_selection_view(state);
  shaula_overlay_ui_install_css();
  load_interaction_mode(state);
  shaula_overlay_ui_load_aspect(state);
  load_background(state);

  if (!gtk_layer_is_supported()) {
    emit_overlay_error(
        "gtk4-layer-shell is not supported by this compositor");
    clear_overlay_state(state);
    return 36;
  }

  state->main_loop = g_main_loop_new(NULL, FALSE);
  if (state->main_loop == NULL) {
    emit_overlay_error("gtk main loop could not be created");
    clear_overlay_state(state);
    return 36;
  }
  setup_overlay_window(state);
  g_main_loop_run(state->main_loop);
  g_main_loop_unref(state->main_loop);
  state->main_loop = NULL;
  clear_overlay_state(state);
  return 0;
}

#ifdef SHAULA_OVERLAY_STANDALONE
int main(void) { return shaula_native_gtk_overlay_run(); }
#endif

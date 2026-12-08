/* Cairo painting for the selection overlay and its cached background surface.
 * Reads the selection view only; it never advances the selection session.
 */
#include "overlay_ui.h"

#include <math.h>
#include <stdio.h>

static void rounded_rect(cairo_t *cr, double x, double y, double w, double h,
                         double r) {
  r = fmin(r, fmin(w, h) / 2.0);
  cairo_new_sub_path(cr);
  cairo_arc(cr, x + r, y + r, r, G_PI, 1.5 * G_PI);
  cairo_arc(cr, x + w - r, y + r, r, 1.5 * G_PI, 2.0 * G_PI);
  cairo_arc(cr, x + w - r, y + h - r, r, 0, 0.5 * G_PI);
  cairo_arc(cr, x + r, y + h - r, r, 0.5 * G_PI, G_PI);
  cairo_close_path(cr);
}

void shaula_overlay_ui_clear_background_surface(ShaulaOverlayState *state) {
  if (state->background_surface != NULL) {
    cairo_surface_destroy(state->background_surface);
    state->background_surface = NULL;
  }
  state->background_surface_width = 0;
  state->background_surface_height = 0;
}

static int handle_index(ShaulaResizeHandle handle) {
  switch (handle) {
  case HANDLE_TOP_LEFT:
    return 0;
  case HANDLE_TOP:
    return 1;
  case HANDLE_TOP_RIGHT:
    return 2;
  case HANDLE_RIGHT:
    return 3;
  case HANDLE_BOTTOM_RIGHT:
    return 4;
  case HANDLE_BOTTOM:
    return 5;
  case HANDLE_BOTTOM_LEFT:
    return 6;
  case HANDLE_LEFT:
    return 7;
  case HANDLE_NONE:
  default:
    return -1;
  }
}

static gboolean ensure_background_surface(ShaulaOverlayState *state, int width,
                                          int height) {
  if (state->background == NULL)
    return FALSE;
  if (width <= 0 || height <= 0)
    return FALSE;
  if (state->background_surface != NULL &&
      state->background_surface_width == width &&
      state->background_surface_height == height) {
    return TRUE;
  }

  shaula_overlay_ui_clear_background_surface(state);
  cairo_surface_t *surface =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
  if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
    cairo_surface_destroy(surface);
    return FALSE;
  }

  cairo_t *surface_cr = cairo_create(surface);
  int source_width = MAX(1, gdk_pixbuf_get_width(state->background));
  int source_height = MAX(1, gdk_pixbuf_get_height(state->background));
  cairo_scale(surface_cr, (double)width / (double)source_width,
              (double)height / (double)source_height);
  gdk_cairo_set_source_pixbuf(surface_cr, state->background, 0, 0);
  cairo_paint(surface_cr);
  cairo_destroy(surface_cr);

  if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
    cairo_surface_destroy(surface);
    return FALSE;
  }

  state->background_surface = surface;
  state->background_surface_width = width;
  state->background_surface_height = height;
  return TRUE;
}

static void draw_background(ShaulaOverlayState *state, cairo_t *cr, int width,
                            int height) {
  /* Pointer resize can redraw dozens of times per second. Cache the scaled
   * background per canvas size so the overlay contract stays interactive
   * instead of re-sampling the full screenshot on every motion frame.
   */
  if (!ensure_background_surface(state, width, height))
    return;
  cairo_set_source_surface(cr, state->background_surface, 0, 0);
  cairo_paint(cr);
}

static void draw_selection_guides(cairo_t *cr, ShaulaRect s, int width,
                                  int height) {
  double dash[] = {5.0, 7.0};
  double left = (double)s.x + 0.5;
  double right = (double)(s.x + s.width) + 0.5;
  double top = (double)s.y + 0.5;
  double bottom = (double)(s.y + s.height) + 0.5;

  cairo_save(cr);
  cairo_set_dash(cr, dash, 2, 0);
  cairo_set_line_width(cr, 1);
  cairo_set_source_rgba(cr, 1, 1, 1, 0.20);

  cairo_move_to(cr, left, 0);
  cairo_line_to(cr, left, height);
  cairo_move_to(cr, right, 0);
  cairo_line_to(cr, right, height);
  cairo_move_to(cr, 0, top);
  cairo_line_to(cr, width, top);
  cairo_move_to(cr, 0, bottom);
  cairo_line_to(cr, width, bottom);
  cairo_stroke(cr);
  cairo_restore(cr);
}

static void draw_handles(ShaulaOverlayState *state, cairo_t *cr, ShaulaRect s) {
  double hw = 6;
  double hh = 6;
  ShaulaResizeHandle emphasized =
      state->selection_view.drag_mode == SHAULA_OVERLAY_DRAG_RESIZE
          ? state->selection_view.active_handle
          : state->selection_view.hover_handle;
  int emphasized_index = handle_index(emphasized);
  ShaulaPoint points[8] = {
      {s.x, s.y},
      {s.x + s.width / 2, s.y},
      {s.x + s.width, s.y},
      {s.x + s.width, s.y + s.height / 2},
      {s.x + s.width, s.y + s.height},
      {s.x + s.width / 2, s.y + s.height},
      {s.x, s.y + s.height},
      {s.x, s.y + s.height / 2},
  };
  for (int i = 0; i < 8; i += 1) {
    double px = (double)points[i].x;
    double py = (double)points[i].y;
    double scale = i == emphasized_index ? 1.45 : 1.0;
    double handle_w = hw * scale;
    double handle_h = hh * scale;
    rounded_rect(cr, px - handle_w / 2, py - handle_h / 2, handle_w, handle_h,
                 2.5);
    if (i == emphasized_index) {
      cairo_set_source_rgba(cr, 0.30, 0.62, 1.0, 0.96);
    } else {
      cairo_set_source_rgba(cr, 1, 1, 1, 0.9);
    }
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 0, 0, 0, i == emphasized_index ? 0.45 : 0.3);
    cairo_set_line_width(cr, 1);
    cairo_stroke(cr);
  }
}

static void draw_badge(cairo_t *cr, ShaulaRect s, int width, int height) {
  char label[48];
  snprintf(label, sizeof(label), "x %d y %d  %d x %d", s.x, s.y, s.width,
           s.height);
  double badge_h = 26;

  cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL,
                         CAIRO_FONT_WEIGHT_NORMAL);
  cairo_set_font_size(cr, 12);
  cairo_text_extents_t extents;
  cairo_text_extents(cr, label, &extents);

  double badge_w = MAX(126.0, extents.width + 22.0);
  double badge_x = (double)shaula_overlay_ui_clamp_int(
      s.x, 8, MAX(8, width - (int)badge_w - 8));
  double badge_y =
      s.y >= 36 ? (double)(s.y - 32)
                : (double)MIN(height - (int)badge_h - 8, s.y + s.height + 8);

  rounded_rect(cr, badge_x, badge_y, badge_w, badge_h, BADGE_RADIUS);
  cairo_set_source_rgba(cr, 0.06, 0.06, 0.08, 0.82);
  cairo_fill_preserve(cr);
  cairo_set_source_rgba(cr, 1, 1, 1, 0.08);
  cairo_set_line_width(cr, 0.5);
  cairo_stroke(cr);

  double text_x = badge_x + (badge_w - extents.width) / 2 - extents.x_bearing;
  double text_y = badge_y + (badge_h - extents.height) / 2 - extents.y_bearing;
  cairo_move_to(cr, text_x, text_y);
  cairo_set_source_rgba(cr, 1, 1, 1, 0.85);
  cairo_show_text(cr, label);
}

void shaula_overlay_ui_draw(GtkDrawingArea *area, cairo_t *cr, int width,
                            int height, gpointer data) {
  (void)area;
  ShaulaOverlayState *state = data;
  cairo_save(cr);
  cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
  cairo_paint(cr);
  cairo_restore(cr);

  draw_background(state, cr, width, height);
  cairo_set_source_rgba(cr, 0, 0, 0, 0.42);
  cairo_rectangle(cr, 0, 0, width, height);
  cairo_fill(cr);

  if (state->selection_view.has_selection) {
    ShaulaRect s = state->selection_view.selection;
    if (state->background != NULL) {
      cairo_save(cr);
      cairo_rectangle(cr, s.x, s.y, s.width, s.height);
      cairo_clip(cr);
      draw_background(state, cr, width, height);
      cairo_restore(cr);
    }
    draw_selection_guides(cr, s, width, height);
    rounded_rect(cr, (double)s.x, (double)s.y, (double)s.width,
                 (double)s.height, 2);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.85);
    cairo_set_line_width(cr, 1.5);
    cairo_stroke(cr);
    draw_handles(state, cr, s);
    draw_badge(cr, s, width, height);
  }
}

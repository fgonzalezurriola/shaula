#ifndef SHAULA_OVERLAY_UI_H
#define SHAULA_OVERLAY_UI_H

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gtk/gtk.h>

#include "overlay_protocol.h"
#include "overlay_selection.h"
#include "overlay_selection_session.h"

/* Private to the shaula-overlay executable. shaula_native_gtk_overlay_run()
 * owns the single state instance and passes it through user_data.
 */
enum {
  TOOLBAR_W = 280,
  TOOLBAR_H = 40,
  PADDING = 12,
  HANDLE_CLEARANCE = 18,
  BADGE_CLEARANCE = 30,
  JITTER = 6,
  PILL_RADIUS = 8,
  TOOLBAR_RADIUS = 14,
  BADGE_RADIUS = 8,
  DROPDOWN_ITEM_H = 32,
  DROPDOWN_PADDING = 6,
  DROPDOWN_RADIUS = 10,
};

typedef enum {
  ASPECT_FREE,
  ASPECT_1_1,
  ASPECT_16_9,
  ASPECT_4_3,
  ASPECT_3_2,
  ASPECT_16_10,
  ASPECT_9_16,
  ASPECT_4_5,
  ASPECT_3_4,
  ASPECT_COUNT,
} ShaulaAspectChoice;

typedef enum {
  INTERACTION_QUICK,
  INTERACTION_AREA,
} ShaulaInteractionMode;

typedef struct ShaulaOverlayState {
  GMainLoop *main_loop;
  GtkWidget *window;
  GtkWidget *area;
  GdkPixbuf *background;
  cairo_surface_t *background_surface;
  int background_surface_width;
  int background_surface_height;
  ShaulaPoint output_origin;
  ShaulaOverlaySelectionSession *selection_session;
  ShaulaOverlayLaunch launch;
  ShaulaOverlaySelectionView selection_view;
  gboolean has_toolbar;
  ShaulaInteractionMode interaction_mode;
  ShaulaPoint toolbar;
  gboolean dropdown_open;
  ShaulaAspectChoice aspect_choice;
  char aspect_output_label[32];
  gboolean suppress_pointer_drag;
  ShaulaOverlayCursor cursor_shape;
  /* GTK widget toolbar */
  GtkWidget *overlay_container;
  GtkWidget *toolbar_box;
  GtkWidget *aspect_button;
  GtkWidget *aspect_label;
  GtkWidget *capture_button;
  GtkWidget *cancel_button;
  GtkWidget *aspect_popover;
  GtkWidget *aspect_list_box;
} ShaulaOverlayState;

/* Unlike CLAMP, an inverted range resolves to low on undersized outputs. */
static inline int shaula_overlay_ui_clamp_int(int value, int low, int high) {
  if (high < low)
    return low;
  if (value < low)
    return low;
  if (value > high)
    return high;
  return value;
}

/* native_gtk_overlay.c */
gboolean shaula_overlay_ui_capture_on_release(ShaulaOverlayState *state);
ShaulaPoint shaula_overlay_ui_output_size(ShaulaOverlayState *state);
void shaula_overlay_ui_sync_selection_view(ShaulaOverlayState *state);
void shaula_overlay_ui_sync_selection_bounds(ShaulaOverlayState *state);
void shaula_overlay_ui_queue_draw(ShaulaOverlayState *state);
/* Both print the JSON outcome and quit the main loop. Confirm is a no-op until
 * the selection is confirmable.
 */
void shaula_overlay_ui_confirm(ShaulaOverlayState *state);
void shaula_overlay_ui_cancel(ShaulaOverlayState *state);

/* overlay_render.c: draw is a GtkDrawingAreaDrawFunc; data is the state. */
void shaula_overlay_ui_draw(GtkDrawingArea *area, cairo_t *cr, int width,
                            int height, gpointer data);
void shaula_overlay_ui_clear_background_surface(ShaulaOverlayState *state);

/* overlay_toolbar.c: CSS covers the toolbar plus the transparent window. */
void shaula_overlay_ui_install_css(void);
gboolean shaula_overlay_ui_load_aspect(ShaulaOverlayState *state);
GtkWidget *shaula_overlay_ui_build_toolbar(ShaulaOverlayState *state);
/* Recomputes placement from the selection, then repositions when it moved. */
void shaula_overlay_ui_update_toolbar(ShaulaOverlayState *state);
void shaula_overlay_ui_reposition_toolbar(ShaulaOverlayState *state);

#endif

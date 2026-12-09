/* Floating GTK toolbar: placement around the selection, the aspect popover, and
 * translating aspect choices into selection-session constraints.
 */
#include "overlay_ui.h"

#include <stdio.h>
#include <stdlib.h>

#define ASPECT_CHOICE_DATA_KEY "shaula-aspect-choice"

static const char *ASPECT_LABELS[ASPECT_COUNT] = {
    "Free",          "1:1 Square",   "16:9 Widescreen",
    "4:3 Standard",  "3:2 Photo",    "16:10 Desktop",
    "9:16 Vertical", "4:5 Portrait", "3:4 Phone photo"};

static const int ASPECT_WIDTHS[ASPECT_COUNT] = {0, 1, 16, 4, 3, 16, 9, 4, 3};
static const int ASPECT_HEIGHTS[ASPECT_COUNT] = {0,  1,  9, 3, 2,
                                                 10, 16, 5, 4};

void shaula_overlay_ui_install_css(void) {
  GtkCssProvider *provider = gtk_css_provider_new();
  /* Only libadwaita and custom themes define accent colors. Plain GTK needs a
   * value or the Capture label is unreadable; the user's gtk.css still wins. */
  const char *css = "@define-color accent_bg_color @theme_selected_bg_color;"
                    "@define-color accent_fg_color @theme_selected_fg_color;"
                    ".shaula-overlay-window, .shaula-overlay-area {"
                    "  background: transparent;"
                    "  background-color: transparent;"
                    "}"
                    ".shaula-overlay-toolbar {"
                    "  background: alpha(@theme_bg_color, 0.92);"
                    "  border: 1px solid alpha(@borders, 0.6);"
                    "  border-radius: 12px;"
                    "  padding: 4px 6px;"
                    "  box-shadow: 0 2px 8px alpha(black, 0.3);"
                    "}"
                    ".shaula-overlay-toolbar button {"
                    "  color: @theme_fg_color;"
                    "  border-radius: 8px;"
                    "  padding: 4px 12px;"
                    "  min-height: 24px;"
                    "}"
                    ".shaula-overlay-toolbar button.flat:hover {"
                    "  background: alpha(@theme_fg_color, 0.08);"
                    "}"
                    ".shaula-overlay-toolbar .shaula-capture-btn {"
                    "  background: alpha(@accent_bg_color, 0.85);"
                    "  color: @accent_fg_color;"
                    "  font-weight: bold;"
                    "  border-radius: 8px;"
                    "}"
                    ".shaula-overlay-toolbar .shaula-capture-btn:hover {"
                    "  background: @accent_bg_color;"
                    "}"
                    ".shaula-overlay-toolbar .shaula-capture-btn:disabled {"
                    "  background: alpha(@theme_fg_color, 0.10);"
                    "  color: alpha(@theme_fg_color, 0.45);"
                    "}"
                    ".shaula-overlay-toolbar .shaula-cancel-btn {"
                    "  background: alpha(#8f3f46, 0.80);"
                    "  color: white;"
                    "  font-weight: bold;"
                    "  border-radius: 8px;"
                    "}"
                    ".shaula-overlay-toolbar .shaula-cancel-btn:hover {"
                    "  background: #8f3f46;"
                    "}"
                    ".shaula-overlay-toolbar .shaula-aspect-btn {"
                    "  color: @theme_fg_color;"
                    "}"
                    ".shaula-overlay-toolbar .shaula-aspect-btn:hover {"
                    "  background: alpha(@theme_fg_color, 0.08);"
                    "}"
                    ".shaula-overlay-aspect-popover contents {"
                    "  background: alpha(@theme_bg_color, 0.95);"
                    "  color: @theme_fg_color;"
                    "  border: 1px solid @borders;"
                    "  border-radius: 10px;"
                    "  padding: 4px;"
                    "}"
                    ".shaula-overlay-aspect-popover .aspect-row {"
                    "  padding: 6px 16px;"
                    "  border-radius: 6px;"
                    "  min-height: 24px;"
                    "}"
                    ".shaula-overlay-aspect-popover .aspect-row:hover {"
                    "  background: alpha(@theme_fg_color, 0.08);"
                    "}"
                    ".shaula-overlay-aspect-popover .aspect-row:selected,"
                    ".shaula-overlay-aspect-popover .aspect-row.selected {"
                    "  background: alpha(@accent_bg_color, 0.25);"
                    "}";
  gtk_css_provider_load_from_data(provider, css, -1);
  GdkDisplay *display = gdk_display_get_default();
  if (display != NULL) {
    gtk_style_context_add_provider_for_display(
        display, GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  }
  g_object_unref(provider);
}

gboolean shaula_overlay_ui_load_aspect(ShaulaOverlayState *state) {
  state->aspect_choice = ASPECT_FREE;
  state->aspect_output_label[0] = '\0';
  if (!state->launch.has_aspect) {
    (void)shaula_overlay_selection_session_set_aspect(
        state->selection_session, FALSE, (ShaulaAspect){0}, TRUE);
    shaula_overlay_ui_sync_selection_view(state);
    return FALSE;
  }

  int w = state->launch.aspect_width;
  int h = state->launch.aspect_height;

  ShaulaAspect aspect = {.width = w, .height = h};
  (void)shaula_overlay_selection_session_set_aspect(
      state->selection_session, TRUE, aspect, TRUE);
  shaula_overlay_ui_sync_selection_view(state);
  snprintf(state->aspect_output_label, sizeof(state->aspect_output_label),
           "%d:%d", w, h);
  for (int i = 1; i < ASPECT_COUNT; i += 1) {
    if (ASPECT_WIDTHS[i] == w && ASPECT_HEIGHTS[i] == h) {
      state->aspect_choice = (ShaulaAspectChoice)i;
      break;
    }
  }
  return TRUE;
}

void shaula_overlay_ui_update_toolbar(ShaulaOverlayState *state) {
  if (!state->selection_view.has_selection)
    return;
  ShaulaRect selection = state->selection_view.selection;
  ShaulaPoint bounds = shaula_overlay_ui_output_size(state);
  int min_x = PADDING;
  int max_x = bounds.x - PADDING - TOOLBAR_W;
  int min_y = PADDING;
  int max_y = bounds.y - PADDING - TOOLBAR_H;
  int centered_x = selection.x + (selection.width - TOOLBAR_W) / 2;
  int below_y = selection.y + selection.height + HANDLE_CLEARANCE;
  int above_y = selection.y - TOOLBAR_H - HANDLE_CLEARANCE - BADGE_CLEARANCE;
  ShaulaPoint candidate;

  if (below_y <= max_y) {
    candidate = (ShaulaPoint){
        .x = shaula_overlay_ui_clamp_int(centered_x, min_x, max_x),
        .y = below_y};
  } else if (above_y >= min_y) {
    candidate = (ShaulaPoint){
        .x = shaula_overlay_ui_clamp_int(centered_x, min_x, max_x),
        .y = above_y};
  } else {
    candidate = (ShaulaPoint){
        .x = shaula_overlay_ui_clamp_int((bounds.x - TOOLBAR_W) / 2, min_x,
                                         max_x),
        .y = bounds.y - (selection.y + selection.height) >= selection.y ? max_y
                                                                        : min_y,
    };
  }

  candidate.x = shaula_overlay_ui_clamp_int(candidate.x, min_x, max_x);
  candidate.y = shaula_overlay_ui_clamp_int(candidate.y, min_y, max_y);
  if (state->has_toolbar && abs(state->toolbar.x - candidate.x) <= JITTER &&
      abs(state->toolbar.y - candidate.y) <= JITTER) {
    return;
  }
  state->toolbar = candidate;
  state->has_toolbar = TRUE;
  shaula_overlay_ui_reposition_toolbar(state);
}

static void apply_aspect_choice(ShaulaOverlayState *state) {
  shaula_overlay_ui_sync_selection_bounds(state);
  gboolean enabled = state->aspect_choice != ASPECT_FREE;
  ShaulaAspect aspect = {0};
  if (enabled) {
    aspect = (ShaulaAspect){
        .width = ASPECT_WIDTHS[(int)state->aspect_choice],
        .height = ASPECT_HEIGHTS[(int)state->aspect_choice],
    };
    snprintf(state->aspect_output_label, sizeof(state->aspect_output_label),
             "%d:%d", aspect.width, aspect.height);
  } else {
    state->aspect_output_label[0] = '\0';
  }
  (void)shaula_overlay_selection_session_set_aspect(
      state->selection_session, enabled, aspect, FALSE);
  shaula_overlay_ui_sync_selection_view(state);
  shaula_overlay_ui_update_toolbar(state);
  state->dropdown_open = FALSE;
  if (state->aspect_popover != NULL)
    gtk_popover_popdown(GTK_POPOVER(state->aspect_popover));
}

static void update_aspect_label(ShaulaOverlayState *state) {
  if (state->aspect_button == NULL)
    return;
  const char *label;
  if (!state->selection_view.has_aspect) {
    label = "Free";
  } else if (state->aspect_output_label[0] != '\0') {
    label = state->aspect_output_label;
  } else {
    label = ASPECT_LABELS[state->aspect_choice];
  }
  char buf[64];
  snprintf(buf, sizeof(buf), "%s ▾", label);
  gtk_button_set_label(GTK_BUTTON(state->aspect_button), buf);
}

static void on_aspect_item_clicked(GtkButton *button, gpointer data) {
  ShaulaOverlayState *state = data;
  int idx = GPOINTER_TO_INT(
      g_object_get_data(G_OBJECT(button), ASPECT_CHOICE_DATA_KEY));
  state->aspect_choice = (ShaulaAspectChoice)idx;
  apply_aspect_choice(state);
  update_aspect_label(state);
  if (state->aspect_popover != NULL)
    gtk_popover_popdown(GTK_POPOVER(state->aspect_popover));
  shaula_overlay_ui_queue_draw(state);
}

static void on_cancel_clicked(GtkButton *button, gpointer data) {
  (void)button;
  ShaulaOverlayState *state = data;
  shaula_overlay_ui_cancel(state);
}

static void on_capture_clicked(GtkButton *button, gpointer data) {
  (void)button;
  ShaulaOverlayState *state = data;
  shaula_overlay_ui_confirm(state);
}

void shaula_overlay_ui_reposition_toolbar(ShaulaOverlayState *state) {
  if (state->toolbar_box == NULL)
    return;
  gboolean visible =
      state->has_toolbar && !shaula_overlay_ui_capture_on_release(state);
  gtk_widget_set_visible(state->toolbar_box, visible);
  if (!visible)
    return;
  gtk_widget_set_margin_start(state->toolbar_box, state->toolbar.x);
  gtk_widget_set_margin_top(state->toolbar_box, state->toolbar.y);
  if (state->capture_button != NULL) {
    gtk_widget_set_sensitive(state->capture_button,
                           state->selection_view.confirmable);
  }
}

GtkWidget *shaula_overlay_ui_build_toolbar(ShaulaOverlayState *state) {
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
  gtk_widget_add_css_class(box, "shaula-overlay-toolbar");

  /* Aspect ratio menu button with popover */
  GtkWidget *aspect_btn = gtk_button_new_with_label("Free ▾");
  gtk_widget_add_css_class(aspect_btn, "flat");
  gtk_widget_add_css_class(aspect_btn, "shaula-aspect-btn");
  state->aspect_button = aspect_btn;

  GtkWidget *popover = gtk_popover_new();
  gtk_widget_add_css_class(popover, "shaula-overlay-aspect-popover");
  gtk_widget_set_parent(popover, aspect_btn);
  state->aspect_popover = popover;

  GtkWidget *list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  for (int i = 0; i < ASPECT_COUNT; i++) {
    GtkWidget *item = gtk_button_new_with_label(ASPECT_LABELS[i]);
    gtk_widget_add_css_class(item, "flat");
    gtk_widget_add_css_class(item, "aspect-row");
    if (i == (int)state->aspect_choice)
      gtk_widget_add_css_class(item, "selected");
    gtk_widget_set_halign(item, GTK_ALIGN_FILL);
    g_object_set_data(G_OBJECT(item), ASPECT_CHOICE_DATA_KEY,
                      GINT_TO_POINTER(i));
    g_signal_connect(item, "clicked", G_CALLBACK(on_aspect_item_clicked),
                     state);
    gtk_box_append(GTK_BOX(list_box), item);
  }
  state->aspect_list_box = list_box;
  gtk_popover_set_child(GTK_POPOVER(popover), list_box);

  g_signal_connect_swapped(aspect_btn, "clicked", G_CALLBACK(gtk_popover_popup),
                           popover);

  GtkWidget *cancel_btn = gtk_button_new_with_label("Discard");
  gtk_widget_add_css_class(cancel_btn, "shaula-cancel-btn");
  g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_cancel_clicked), state);
  state->cancel_button = cancel_btn;
  gtk_box_append(GTK_BOX(box), cancel_btn);

  gtk_box_append(GTK_BOX(box), aspect_btn);

  GtkWidget *capture_btn = gtk_button_new_with_label("Capture");
  gtk_widget_add_css_class(capture_btn, "shaula-capture-btn");
  gtk_widget_set_sensitive(capture_btn,
                           state->selection_view.confirmable);
  g_signal_connect(capture_btn, "clicked", G_CALLBACK(on_capture_clicked),
                   state);
  state->capture_button = capture_btn;
  gtk_box_append(GTK_BOX(box), capture_btn);

  state->toolbar_box = box;
  update_aspect_label(state);
  return box;
}

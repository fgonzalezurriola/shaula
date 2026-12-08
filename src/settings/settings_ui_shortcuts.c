/* Global Shortcuts section: provider status, enable/repair actions, and the
 * preferred-binding editor.
 */
#include "settings_ui.h"

#include "settings_shortcuts.h"

static void set_shortcut_action_visible(GtkWidget *button, gboolean visible) {
  GtkWidget *container = gtk_widget_get_parent(button);
  gtk_widget_set_visible(container != NULL ? container : button, visible);
}

gboolean shaula_settings_ui_refresh_shortcuts_status(ShaulaSettingsUi *ui) {
  g_autofree char *error = NULL;
  ShaulaShortcutResult result =
      shaula_shortcuts_query(&ui->shortcuts, &error);
  if (ui->shortcuts_state_label != NULL) {
    gtk_label_set_text(GTK_LABEL(ui->shortcuts_state_label),
                       shaula_settings_shortcut_state_text(ui->shortcuts.state));
    if (shaula_settings_shortcut_state_is_warning(ui->shortcuts.state))
      gtk_widget_add_css_class(ui->shortcuts_state_label, "error");
    else
      gtk_widget_remove_css_class(ui->shortcuts_state_label, "error");
  }
  if (ui->shortcuts_backend_label != NULL) {
    g_autofree char *backend = g_strdup_printf(
        "Status: %s%s%s", shaula_settings_shortcut_state_text(ui->shortcuts.state),
        ui->shortcuts.state == SHAULA_SHORTCUT_STATE_ACTIVE ? " via " : "",
        ui->shortcuts.state == SHAULA_SHORTCUT_STATE_ACTIVE
            ? shaula_settings_shortcut_backend_text(ui->shortcuts.backend)
            : "");
    gtk_label_set_text(GTK_LABEL(ui->shortcuts_backend_label), backend);
  }
  if (ui->shortcuts_installation_label != NULL) {
    gtk_label_set_text(
        GTK_LABEL(ui->shortcuts_installation_label),
        shaula_settings_shortcut_registration_text(&ui->shortcuts));
  }
  if (ui->shortcuts_detail_label != NULL) {
    g_autofree char *detail = g_strdup_printf(
        "Quick capture: %s\nArea capture: %s\nFullscreen capture: %s\n"
        "All-screens capture: %s",
        ui->shortcuts.triggers[0] != NULL ? ui->shortcuts.triggers[0]
                                            : "Ctrl+Shift+1",
        ui->shortcuts.triggers[1] != NULL ? ui->shortcuts.triggers[1]
                                            : "Ctrl+Shift+2",
        ui->shortcuts.triggers[2] != NULL ? ui->shortcuts.triggers[2]
                                            : "Ctrl+Shift+3",
        ui->shortcuts.triggers[3] != NULL ? ui->shortcuts.triggers[3]
                                            : "Ctrl+Shift+4");
    gtk_label_set_text(GTK_LABEL(ui->shortcuts_detail_label), detail);
    gtk_widget_set_visible(
        ui->shortcuts_detail_label,
        ui->shortcuts.state == SHAULA_SHORTCUT_STATE_ACTIVE ||
            ui->shortcuts.state == SHAULA_SHORTCUT_STATE_PERMISSION_PENDING ||
            ui->shortcuts.state == SHAULA_SHORTCUT_STATE_PERMISSION_DENIED ||
            ui->shortcuts.state == SHAULA_SHORTCUT_STATE_RECONNECTING);
  }
  if (ui->shortcuts_warning_box != NULL) {
    gboolean unavailable =
        ui->shortcuts.state == SHAULA_SHORTCUT_STATE_UNSUPPORTED ||
        ui->shortcuts.state == SHAULA_SHORTCUT_STATE_PROVIDER_UNAVAILABLE;
    gtk_widget_set_visible(ui->shortcuts_warning_box, unavailable);
    if (unavailable) {
      gtk_label_set_text(
          GTK_LABEL(ui->shortcuts_warning_label),
          "Global shortcuts are unavailable\n"
          "Your desktop does not provide a working XDG GlobalShortcuts "
          "portal. Captures still work from Open Shaula Menu.");
    }
  }
  if (ui->shortcuts_enable_button != NULL) {
    gboolean can_enable = shaula_settings_shortcut_can_enable(&ui->shortcuts);
    gtk_button_set_label(
        GTK_BUTTON(ui->shortcuts_enable_button),
        ui->shortcuts.state == SHAULA_SHORTCUT_STATE_UNSUPPORTED
            ? "Try Again"
            : "Enable");
    set_shortcut_action_visible(ui->shortcuts_enable_button, can_enable);
    gtk_widget_set_sensitive(ui->shortcuts_enable_button, can_enable);
  }
  if (ui->shortcuts_disable_button != NULL) {
    gboolean can_disable = shaula_settings_shortcut_can_disable(&ui->shortcuts);
    set_shortcut_action_visible(ui->shortcuts_disable_button, can_disable);
    gtk_widget_set_sensitive(ui->shortcuts_disable_button, can_disable);
  }
  if (ui->shortcuts_configure_button != NULL) {
    gboolean can_configure =
        ui->shortcuts.backend == SHAULA_SHORTCUT_BACKEND_PORTAL &&
        ui->shortcuts.provider_running &&
        (ui->shortcuts.state == SHAULA_SHORTCUT_STATE_ACTIVE ||
         ui->shortcuts.state == SHAULA_SHORTCUT_STATE_PERMISSION_PENDING);
    set_shortcut_action_visible(ui->shortcuts_configure_button, TRUE);
    gtk_widget_set_sensitive(ui->shortcuts_configure_button, can_configure);
  }
  if (ui->shortcuts_repair_button != NULL) {
    gboolean can_repair = shaula_settings_shortcut_can_repair(&ui->shortcuts);
    set_shortcut_action_visible(ui->shortcuts_repair_button, can_repair);
    gtk_widget_set_sensitive(ui->shortcuts_repair_button, can_repair);
  }
  if (ui->shortcuts_recheck_button != NULL) {
    gboolean can_recheck =
        !shaula_settings_shortcut_can_enable(&ui->shortcuts);
    set_shortcut_action_visible(ui->shortcuts_recheck_button, can_recheck);
    gtk_widget_set_sensitive(ui->shortcuts_recheck_button, can_recheck);
  }
  if (result != SHAULA_SHORTCUT_RESULT_OK && error != NULL)
    shaula_settings_ui_set_status(ui, error, TRUE);
  return result == SHAULA_SHORTCUT_RESULT_OK;
}

typedef enum {
  SHORTCUT_OPERATION_ENABLE,
  SHORTCUT_OPERATION_DISABLE,
  SHORTCUT_OPERATION_REPAIR,
} ShortcutOperation;

static void run_shortcut_operation(ShaulaSettingsUi *ui,
                                   ShortcutOperation operation) {
  ShaulaShortcutOptions options = {.remember_choice = TRUE};
  g_autofree char *error = NULL;
  ShaulaShortcutResult result;
  if (operation == SHORTCUT_OPERATION_ENABLE)
    result = shaula_shortcuts_enable(&options, &ui->shortcuts, &error);
  else if (operation == SHORTCUT_OPERATION_DISABLE)
    result = shaula_shortcuts_disable(&options, &ui->shortcuts, &error);
  else
    result = shaula_shortcuts_repair(&options, &ui->shortcuts, &error);
  shaula_settings_ui_refresh_shortcuts_status(ui);
  if (result != SHAULA_SHORTCUT_RESULT_OK) {
    shaula_settings_ui_set_status(
        ui, error != NULL ? error : "Shortcut operation failed.", TRUE);
    return;
  }
  if (ui->shortcuts.state == SHAULA_SHORTCUT_STATE_UNSUPPORTED)
    shaula_settings_ui_set_status(
        ui,
        "Automatic global shortcuts are unavailable on this desktop. "
        "Desktop launcher actions remain available.",
        FALSE);
  else if (ui->shortcuts.state == SHAULA_SHORTCUT_STATE_PERMISSION_DENIED)
    shaula_settings_ui_set_status(
        ui,
        "The desktop declined the shortcut request. You can repair or "
        "reconfigure it later.",
        FALSE);
  else if (ui->shortcuts.state == SHAULA_SHORTCUT_STATE_PERMISSION_PENDING)
    shaula_settings_ui_set_status(
        ui, "Waiting for the desktop to approve the shortcut request.", FALSE);
  else if (operation == SHORTCUT_OPERATION_DISABLE)
    shaula_settings_ui_set_status(
        ui, "Capture shortcuts disabled. Your choice was remembered.", FALSE);
  else if (operation == SHORTCUT_OPERATION_REPAIR)
    shaula_settings_ui_set_status(
        ui, "Capture shortcuts repaired or reconfigured.", FALSE);
  else
    shaula_settings_ui_set_status(ui, "Capture shortcuts enabled.", FALSE);
}

static void on_shortcuts_enable_clicked(GtkButton *button, gpointer data) {
  (void)button;
  ShaulaSettingsUi *ui = data;
  run_shortcut_operation(ui, SHORTCUT_OPERATION_ENABLE);
}

static void on_shortcuts_disable_clicked(GtkButton *button, gpointer data) {
  (void)button;
  ShaulaSettingsUi *ui = data;
  run_shortcut_operation(ui, SHORTCUT_OPERATION_DISABLE);
}

static void on_shortcuts_repair_clicked(GtkButton *button, gpointer data) {
  (void)button;
  ShaulaSettingsUi *ui = data;
  run_shortcut_operation(ui, SHORTCUT_OPERATION_REPAIR);
}

static void on_shortcuts_configure_clicked(GtkButton *button, gpointer data) {
  (void)button;
  ShaulaSettingsUi *ui = data;
  run_shortcut_operation(ui, SHORTCUT_OPERATION_REPAIR);
  if (ui->shortcuts.state != SHAULA_SHORTCUT_STATE_PROVIDER_UNAVAILABLE &&
      ui->shortcuts.state != SHAULA_SHORTCUT_STATE_CONFIG_INVALID)
    shaula_settings_ui_set_status(
        ui, "Desktop shortcut configuration requested.", FALSE);
}

static void update_shortcut_preference_entries(
    ShaulaSettingsUi *ui, const ShaulaShortcutPreferences *preferences) {
  for (guint i = 0; i < SHAULA_SHORTCUT_COUNT; i++) {
    if (ui->shortcuts_preference_entries[i] != NULL)
      gtk_editable_set_text(
          GTK_EDITABLE(ui->shortcuts_preference_entries[i]),
          preferences->triggers[i] != NULL ? preferences->triggers[i] : "");
  }
}

static void on_shortcuts_preferences_save_clicked(GtkButton *button,
                                                  gpointer data) {
  (void)button;
  ShaulaSettingsUi *ui = data;
  ShaulaShortcutPreferences requested = {0};
  for (guint i = 0; i < SHAULA_SHORTCUT_COUNT; i++) {
    requested.triggers[i] = g_strdup(gtk_editable_get_text(
        GTK_EDITABLE(ui->shortcuts_preference_entries[i])));
  }
  ShaulaShortcutOptions options = {.remember_choice = FALSE};
  g_autofree char *error = NULL;
  ShaulaShortcutResult result = shaula_shortcuts_preferences_apply(
      &requested, &options, &ui->shortcuts, &error);
  shaula_shortcut_preferences_clear(&requested);
  if (result != SHAULA_SHORTCUT_RESULT_OK) {
    shaula_settings_ui_refresh_shortcuts_status(ui);
    shaula_settings_ui_set_status(
        ui, error != NULL ? error : "Shortcut preferences could not be saved.",
        TRUE);
    return;
  }

  ShaulaShortcutPreferences normalized;
  shaula_shortcut_preferences_init_defaults(&normalized);
  if (shaula_shortcuts_preferences_load(&normalized, &error) !=
      SHAULA_SHORTCUT_RESULT_OK) {
    shaula_shortcut_preferences_clear(&normalized);
    shaula_settings_ui_set_status(
        ui,
        error != NULL ? error : "Shortcut preferences could not be reloaded.",
        TRUE);
    return;
  }
  shaula_shortcut_preferences_clear(&ui->shortcut_preferences);
  ui->shortcut_preferences = normalized;
  update_shortcut_preference_entries(ui, &ui->shortcut_preferences);
  shaula_settings_ui_refresh_shortcuts_status(ui);
  if (ui->shortcuts.backend == SHAULA_SHORTCUT_BACKEND_PORTAL)
    shaula_settings_ui_set_status(
        ui, "Preferred shortcuts saved and sent to the desktop portal.", FALSE);
  else if (ui->shortcuts.backend == SHAULA_SHORTCUT_BACKEND_NIRI)
    shaula_settings_ui_set_status(
        ui, "Preferred shortcuts saved and applied to the managed Niri block.",
        FALSE);
  else
    shaula_settings_ui_set_status(
        ui, "Preferred shortcuts saved for the next supported desktop.", FALSE);
}

static void on_shortcuts_preferences_reset_clicked(GtkButton *button,
                                                   gpointer data) {
  (void)button;
  ShaulaSettingsUi *ui = data;
  ShaulaShortcutPreferences defaults;
  shaula_shortcut_preferences_init_defaults(&defaults);
  update_shortcut_preference_entries(ui, &defaults);
  shaula_shortcut_preferences_clear(&defaults);
  shaula_settings_ui_set_status(
      ui, "Default shortcuts loaded. Select Save Bindings to apply them.",
      FALSE);
}

static void on_shortcuts_recheck_clicked(GtkButton *button, gpointer data) {
  (void)button;
  ShaulaSettingsUi *ui = data;
  shaula_settings_ui_refresh_shortcuts_status(ui);
  shaula_settings_ui_set_status(ui, "Shortcut status rechecked.", FALSE);
}

/* Opens the universal capture menu asynchronously so Settings remains usable
 * while the independent launcher window is open. */
static void on_shortcuts_menu_clicked(GtkButton *button, gpointer data) {
  (void)button;
  ShaulaSettingsUi *ui = data;
  char *argv[] = {ui->shaula_bin, "launch", NULL};
  g_autoptr(GError) error = NULL;
  if (!g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL,
                     &error)) {
    shaula_settings_ui_set_status(ui, error->message, TRUE);
    return;
  }
  shaula_settings_ui_set_status(ui, "Shaula menu opened.", FALSE);
}

void shaula_settings_ui_append_shortcuts_section(ShaulaSettingsUi *ui,
                                                 GtkWidget *box) {
  GtkWidget *shortcuts_heading = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *shortcuts_title = gtk_label_new("Global Shortcuts");
  gtk_widget_add_css_class(shortcuts_title, "section-title");
  gtk_label_set_xalign(GTK_LABEL(shortcuts_title), 0.0);
  gtk_widget_set_hexpand(shortcuts_title, TRUE);
  GtkWidget *optional_label = gtk_label_new("Optional");
  gtk_widget_add_css_class(optional_label, "description");
  gtk_widget_set_valign(optional_label, GTK_ALIGN_END);
  gtk_box_append(GTK_BOX(shortcuts_heading), shortcuts_title);
  gtk_box_append(GTK_BOX(shortcuts_heading), optional_label);
  gtk_box_append(GTK_BOX(box), shortcuts_heading);

  GtkWidget *shortcuts_card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
  gtk_widget_add_css_class(shortcuts_card, "settings-row");
  gtk_widget_set_margin_start(shortcuts_card, 16);
  gtk_widget_set_margin_end(shortcuts_card, 16);
  GtkWidget *shortcuts_description = gtk_label_new(
      "Choose preferred bindings for Quick, Area, Fullscreen, and All Screens. "
      "Use forms such as Ctrl+Alt+P, Super+F8, or Ctrl+Shift+1. The desktop "
      "portal may present an approval step or replace a preference with its "
      "approved mapping. The Shaula menu always remains available.");
  gtk_label_set_xalign(GTK_LABEL(shortcuts_description), 0.0);
  gtk_label_set_wrap(GTK_LABEL(shortcuts_description), TRUE);
  gtk_widget_add_css_class(shortcuts_description, "description");
  gtk_box_append(GTK_BOX(shortcuts_card), shortcuts_description);

  ui->shortcuts_warning_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
  gtk_widget_add_css_class(ui->shortcuts_warning_box, "shortcut-warning");
  GtkWidget *warning_icon =
      gtk_image_new_from_icon_name("dialog-warning-symbolic");
  gtk_widget_set_valign(warning_icon, GTK_ALIGN_START);
  ui->shortcuts_warning_label = gtk_label_new("");
  gtk_label_set_xalign(GTK_LABEL(ui->shortcuts_warning_label), 0.0);
  gtk_label_set_wrap(GTK_LABEL(ui->shortcuts_warning_label), TRUE);
  gtk_widget_set_hexpand(ui->shortcuts_warning_label, TRUE);
  gtk_box_append(GTK_BOX(ui->shortcuts_warning_box), warning_icon);
  gtk_box_append(GTK_BOX(ui->shortcuts_warning_box),
                 ui->shortcuts_warning_label);
  gtk_widget_set_visible(ui->shortcuts_warning_box, FALSE);
  gtk_box_append(GTK_BOX(shortcuts_card), ui->shortcuts_warning_box);

  ui->shortcuts_state_label = gtk_label_new("Checking shortcut status…");
  gtk_widget_set_visible(ui->shortcuts_state_label, FALSE);
  ui->shortcuts_backend_label = gtk_label_new("Status: checking…");
  gtk_label_set_xalign(GTK_LABEL(ui->shortcuts_backend_label), 0.0);
  gtk_box_append(GTK_BOX(shortcuts_card), ui->shortcuts_backend_label);
  ui->shortcuts_installation_label = gtk_label_new("");
  gtk_widget_set_visible(ui->shortcuts_installation_label, FALSE);

  ui->shortcuts_detail_label = gtk_label_new("");
  gtk_label_set_xalign(GTK_LABEL(ui->shortcuts_detail_label), 0.0);
  gtk_label_set_wrap(GTK_LABEL(ui->shortcuts_detail_label), TRUE);
  gtk_widget_add_css_class(ui->shortcuts_detail_label, "description");
  gtk_box_append(GTK_BOX(shortcuts_card), ui->shortcuts_detail_label);

  GtkWidget *preferences_label = gtk_label_new("Preferred bindings");
  gtk_label_set_xalign(GTK_LABEL(preferences_label), 0.0);
  gtk_widget_add_css_class(preferences_label, "shortcut-preferences-title");
  gtk_box_append(GTK_BOX(shortcuts_card), preferences_label);

  GtkWidget *preferences_grid = gtk_grid_new();
  gtk_grid_set_column_spacing(GTK_GRID(preferences_grid), 16);
  gtk_grid_set_row_spacing(GTK_GRID(preferences_grid), 8);
  const char *preference_names[SHAULA_SHORTCUT_COUNT] = {
      "Quick capture", "Area capture", "Fullscreen capture", "All screens"};
  for (guint i = 0; i < SHAULA_SHORTCUT_COUNT; i++) {
    GtkWidget *label = gtk_label_new(preference_names[i]);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0);
    gtk_widget_set_hexpand(label, TRUE);
    ui->shortcuts_preference_entries[i] = GTK_ENTRY(gtk_entry_new());
    gtk_entry_set_placeholder_text(ui->shortcuts_preference_entries[i],
                                   "Ctrl+Shift+1");
    gtk_widget_set_size_request(
        GTK_WIDGET(ui->shortcuts_preference_entries[i]), 220, -1);
    gtk_editable_set_text(
        GTK_EDITABLE(ui->shortcuts_preference_entries[i]),
        ui->shortcut_preferences.triggers[i] != NULL
            ? ui->shortcut_preferences.triggers[i]
            : "");
    gtk_grid_attach(GTK_GRID(preferences_grid), label, 0, (int)i, 1, 1);
    gtk_grid_attach(GTK_GRID(preferences_grid),
                    GTK_WIDGET(ui->shortcuts_preference_entries[i]), 1,
                    (int)i, 1, 1);
  }
  gtk_box_append(GTK_BOX(shortcuts_card), preferences_grid);

  GtkWidget *shortcut_buttons = gtk_flow_box_new();
  gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(shortcut_buttons),
                                  GTK_SELECTION_NONE);
  gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(shortcut_buttons), 8);
  gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(shortcut_buttons), 8);
  gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(shortcut_buttons), 3);
  ui->shortcuts_menu_button = gtk_button_new_with_label("Open Shaula Menu");
  ui->shortcuts_enable_button = gtk_button_new_with_label("Enable");
  gtk_widget_add_css_class(ui->shortcuts_enable_button, "suggested-action");
  ui->shortcuts_disable_button = gtk_button_new_with_label("Disable");
  ui->shortcuts_configure_button =
      gtk_button_new_with_label("Desktop Configuration");
  ui->shortcuts_preferences_save_button =
      gtk_button_new_with_label("Save Bindings");
  gtk_widget_add_css_class(ui->shortcuts_preferences_save_button,
                           "suggested-action");
  ui->shortcuts_preferences_reset_button =
      gtk_button_new_with_label("Use Defaults");
  ui->shortcuts_repair_button = gtk_button_new_with_label("Repair");
  ui->shortcuts_recheck_button = gtk_button_new_with_label("Check Again");
  gtk_flow_box_append(GTK_FLOW_BOX(shortcut_buttons),
                      ui->shortcuts_menu_button);
  gtk_flow_box_append(GTK_FLOW_BOX(shortcut_buttons),
                      ui->shortcuts_enable_button);
  gtk_flow_box_append(GTK_FLOW_BOX(shortcut_buttons),
                      ui->shortcuts_disable_button);
  gtk_flow_box_append(GTK_FLOW_BOX(shortcut_buttons),
                      ui->shortcuts_configure_button);
  gtk_flow_box_append(GTK_FLOW_BOX(shortcut_buttons),
                      ui->shortcuts_preferences_save_button);
  gtk_flow_box_append(GTK_FLOW_BOX(shortcut_buttons),
                      ui->shortcuts_preferences_reset_button);
  gtk_flow_box_append(GTK_FLOW_BOX(shortcut_buttons),
                      ui->shortcuts_repair_button);
  gtk_flow_box_append(GTK_FLOW_BOX(shortcut_buttons),
                      ui->shortcuts_recheck_button);
  gtk_box_append(GTK_BOX(shortcuts_card), shortcut_buttons);
  gtk_box_append(GTK_BOX(box), shortcuts_card);

  g_signal_connect(ui->shortcuts_enable_button, "clicked",
                   G_CALLBACK(on_shortcuts_enable_clicked), ui);
  g_signal_connect(ui->shortcuts_disable_button, "clicked",
                   G_CALLBACK(on_shortcuts_disable_clicked), ui);
  g_signal_connect(ui->shortcuts_configure_button, "clicked",
                   G_CALLBACK(on_shortcuts_configure_clicked), ui);
  g_signal_connect(ui->shortcuts_preferences_save_button, "clicked",
                   G_CALLBACK(on_shortcuts_preferences_save_clicked), ui);
  g_signal_connect(ui->shortcuts_preferences_reset_button, "clicked",
                   G_CALLBACK(on_shortcuts_preferences_reset_clicked), ui);
  g_signal_connect(ui->shortcuts_repair_button, "clicked",
                   G_CALLBACK(on_shortcuts_repair_clicked), ui);
  g_signal_connect(ui->shortcuts_recheck_button, "clicked",
                   G_CALLBACK(on_shortcuts_recheck_clicked), ui);
  g_signal_connect(ui->shortcuts_menu_button, "clicked",
                   G_CALLBACK(on_shortcuts_menu_clicked), ui);
}

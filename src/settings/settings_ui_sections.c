/* Form sections backed by config.toml (capture, Preview, saving, notifications)
 * plus the Noctalia integration card. Saving the collected values belongs to
 * native_gtk_settings.c.
 */
#include "settings_ui.h"

#include "config/noctalia_managed.h"

static const int SETTINGS_CONTROL_W = 132;
static const int SETTINGS_SWITCH_W = 46;
static const int SETTINGS_SWITCH_H = 26;

void shaula_settings_ui_read_controls(ShaulaSettingsUi *ui,
                                      ShaulaSettingsConfig *config) {
  config->region_mode =
      (RegionMode)gtk_drop_down_get_selected(ui->region_combo);
  config->window_mode =
      (WindowMode)gtk_drop_down_get_selected(ui->window_combo);
  config->focused = gtk_switch_get_active(ui->focused_switch);
  config->close_preview_on_save =
      gtk_switch_get_active(ui->close_preview_on_save_switch);
  SizePreset size = (SizePreset)gtk_drop_down_get_selected(ui->size_combo);
  shaula_settings_apply_size_preset(config, size);
  PositionPreset position =
      (PositionPreset)gtk_drop_down_get_selected(ui->position_combo);
  shaula_settings_apply_position_preset(config, position);
  config->quick_skip_preview = !gtk_switch_get_active(ui->quick_open_switch);
  config->quick_copy = gtk_switch_get_active(ui->quick_copy_switch);
  config->quick_save = gtk_switch_get_active(ui->quick_save_switch);
  config->area_skip_preview = !gtk_switch_get_active(ui->area_open_switch);
  config->area_copy = gtk_switch_get_active(ui->area_copy_switch);
  config->area_save = gtk_switch_get_active(ui->area_save_switch);
  config->fullscreen_skip_preview = !gtk_switch_get_active(ui->fullscreen_open_switch);
  config->fullscreen_copy = gtk_switch_get_active(ui->fullscreen_copy_switch);
  config->fullscreen_save = gtk_switch_get_active(ui->fullscreen_save_switch);
  config->all_screens_skip_preview = !gtk_switch_get_active(ui->all_screens_open_switch);
  config->all_screens_copy =
      gtk_switch_get_active(ui->all_screens_copy_switch);
  config->all_screens_save =
      gtk_switch_get_active(ui->all_screens_save_switch);
  g_free(config->save_folder);
  config->save_folder =
      g_strdup(gtk_editable_get_text(GTK_EDITABLE(ui->save_folder_entry)));
  g_free(config->filename_template);
  config->filename_template = g_strdup(
      gtk_editable_get_text(GTK_EDITABLE(ui->filename_template_entry)));
  config->notifications_success =
      gtk_switch_get_active(ui->notifications_success_switch);
  config->notifications_errors =
      gtk_switch_get_active(ui->notifications_errors_switch);
  config->notifications_thumbnails =
      gtk_switch_get_active(ui->notifications_thumbnails_switch);
}

static void update_dynamic_controls(ShaulaSettingsUi *ui) {
  gboolean floating =
      gtk_drop_down_get_selected(ui->window_combo) == WINDOW_FLOATING;
  gtk_widget_set_sensitive(GTK_WIDGET(ui->size_combo), floating);
  gtk_widget_set_sensitive(GTK_WIDGET(ui->position_combo), floating);
  gtk_widget_set_sensitive(GTK_WIDGET(ui->quick_copy_switch), TRUE);
  gtk_widget_set_sensitive(GTK_WIDGET(ui->quick_save_switch),
                           !gtk_switch_get_active(ui->quick_open_switch));
  gtk_widget_set_sensitive(GTK_WIDGET(ui->area_copy_switch), TRUE);
  gtk_widget_set_sensitive(GTK_WIDGET(ui->area_save_switch),
                           !gtk_switch_get_active(ui->area_open_switch));
  gtk_widget_set_sensitive(GTK_WIDGET(ui->fullscreen_copy_switch), TRUE);
  gtk_widget_set_sensitive(GTK_WIDGET(ui->fullscreen_save_switch),
                           !gtk_switch_get_active(ui->fullscreen_open_switch));
  gtk_widget_set_sensitive(GTK_WIDGET(ui->all_screens_copy_switch), TRUE);
  gtk_widget_set_sensitive(
      GTK_WIDGET(ui->all_screens_save_switch),
      !gtk_switch_get_active(ui->all_screens_open_switch));
}

/* Connected to notify signals, so the GParamSpec argument must stay in the
 * signature for user_data to arrive in the right slot.
 */
static void on_control_changed(GObject *object, GParamSpec *pspec,
                               gpointer data) {
  (void)object;
  (void)pspec;
  update_dynamic_controls(data);
}

GtkWidget *shaula_settings_ui_labeled_row(const char *label, GtkWidget *child) {
  GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
  gtk_widget_add_css_class(row, "settings-row");
  GtkWidget *text = gtk_label_new(label);
  gtk_widget_set_hexpand(text, TRUE);
  gtk_label_set_xalign(GTK_LABEL(text), 0.0);
  GtkWidget *control_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_size_request(control_slot, SETTINGS_CONTROL_W, -1);
  gtk_widget_set_halign(control_slot, GTK_ALIGN_END);
  gtk_widget_set_hexpand(control_slot, FALSE);
  const gboolean fixed_control = GTK_IS_SWITCH(child);
  if (fixed_control)
    gtk_widget_set_size_request(child, SETTINGS_SWITCH_W, SETTINGS_SWITCH_H);
  gtk_widget_set_halign(child, fixed_control ? GTK_ALIGN_END : GTK_ALIGN_FILL);
  gtk_widget_set_valign(child, GTK_ALIGN_CENTER);
  gtk_widget_set_hexpand(child, !fixed_control);
  gtk_box_append(GTK_BOX(row), text);
  gtk_box_append(GTK_BOX(control_slot), child);
  gtk_box_append(GTK_BOX(row), control_slot);
  return row;
}

static GtkWidget *labeled_description_row(const char *label,
                                          const char *description,
                                          GtkWidget *child) {
  GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
  gtk_widget_add_css_class(row, "settings-row");
  GtkWidget *text_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
  gtk_widget_set_hexpand(text_box, TRUE);
  GtkWidget *title = gtk_label_new(label);
  gtk_label_set_xalign(GTK_LABEL(title), 0.0);
  GtkWidget *body = gtk_label_new(description);
  gtk_widget_add_css_class(body, "description");
  gtk_label_set_xalign(GTK_LABEL(body), 0.0);
  gtk_label_set_wrap(GTK_LABEL(body), TRUE);
  gtk_box_append(GTK_BOX(text_box), title);
  gtk_box_append(GTK_BOX(text_box), body);
  GtkWidget *control_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_size_request(control_slot, SETTINGS_CONTROL_W, -1);
  gtk_widget_set_halign(control_slot, GTK_ALIGN_END);
  if (GTK_IS_SWITCH(child))
    gtk_widget_set_size_request(child, SETTINGS_SWITCH_W, SETTINGS_SWITCH_H);
  gtk_widget_set_halign(child, GTK_ALIGN_END);
  gtk_widget_set_valign(child, GTK_ALIGN_CENTER);
  gtk_box_append(GTK_BOX(row), text_box);
  gtk_box_append(GTK_BOX(control_slot), child);
  gtk_box_append(GTK_BOX(row), control_slot);
  return row;
}

static GtkSwitch *make_switch(ShaulaSettingsUi *ui, gboolean active) {
  GtkSwitch *sw = GTK_SWITCH(gtk_switch_new());
  gtk_switch_set_active(sw, active);
  g_signal_connect(sw, "notify::active", G_CALLBACK(on_control_changed), ui);
  return sw;
}

static void add_matrix_row(ShaulaSettingsUi *ui, GtkWidget *grid, int row,
                           const char *label, GtkSwitch **open_sw,
                           GtkSwitch **copy_sw, GtkSwitch **save_sw,
                           gboolean skip_val, gboolean copy_val,
                           gboolean save_val) {
  GtkWidget *row_label = gtk_label_new(label);
  gtk_label_set_xalign(GTK_LABEL(row_label), 0.0);
  gtk_widget_set_hexpand(row_label, TRUE);
  gtk_grid_attach(GTK_GRID(grid), row_label, 0, row, 1, 1);

  *open_sw = make_switch(ui, !skip_val);
  *copy_sw = make_switch(ui, copy_val);
  *save_sw = make_switch(ui, save_val);

  gtk_widget_set_halign(GTK_WIDGET(*open_sw), GTK_ALIGN_CENTER);
  gtk_widget_set_halign(GTK_WIDGET(*copy_sw), GTK_ALIGN_CENTER);
  gtk_widget_set_halign(GTK_WIDGET(*save_sw), GTK_ALIGN_CENTER);

  gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(*open_sw), 1, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(*copy_sw), 2, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(*save_sw), 3, row, 1, 1);
}

static void on_folder_response(GtkNativeDialog *dialog, int response,
                               gpointer data) {
  ShaulaSettingsUi *ui = data;
  if (response == GTK_RESPONSE_ACCEPT) {
    GtkFileChooser *chooser = GTK_FILE_CHOOSER(dialog);
    GFile *file = gtk_file_chooser_get_file(chooser);
    if (file != NULL) {
      char *path = g_file_get_path(file);
      if (path != NULL)
        gtk_editable_set_text(GTK_EDITABLE(ui->save_folder_entry), path);
      g_free(path);
      g_object_unref(file);
    }
  }
  g_object_unref(dialog);
}

static void on_select_folder_clicked(GtkButton *button, gpointer data) {
  (void)button;
  ShaulaSettingsUi *ui = data;
  GtkFileChooserNative *dialog = gtk_file_chooser_native_new(
      "Select Shaula Directory", GTK_WINDOW(ui->window),
      GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER, "Select", "Cancel");
  g_signal_connect(dialog, "response", G_CALLBACK(on_folder_response), ui);
  gtk_native_dialog_show(GTK_NATIVE_DIALOG(dialog));
}

static GtkWidget *folder_row(ShaulaSettingsUi *ui) {
  GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  gtk_widget_add_css_class(row, "settings-row");
  GtkWidget *label = gtk_label_new("Default save folder");
  gtk_label_set_xalign(GTK_LABEL(label), 0.0);
  gtk_widget_set_hexpand(label, TRUE);
  ui->save_folder_entry = GTK_ENTRY(gtk_entry_new());
  gtk_editable_set_text(GTK_EDITABLE(ui->save_folder_entry),
                        ui->config.save_folder != NULL
                            ? ui->config.save_folder
                            : "~/Pictures/shaula");
  gtk_widget_set_hexpand(GTK_WIDGET(ui->save_folder_entry), TRUE);
  GtkWidget *button = gtk_button_new_with_label("Select Directory");
  g_signal_connect(button, "clicked", G_CALLBACK(on_select_folder_clicked), ui);
  gtk_box_append(GTK_BOX(row), label);
  gtk_box_append(GTK_BOX(row), GTK_WIDGET(ui->save_folder_entry));
  gtk_box_append(GTK_BOX(row), button);
  return row;
}

static GtkWidget *filename_template_row(ShaulaSettingsUi *ui) {
  GtkWidget *row = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  gtk_widget_add_css_class(row, "settings-row");
  GtkWidget *heading = gtk_label_new("Filename template");
  gtk_label_set_xalign(GTK_LABEL(heading), 0.0);
  GtkWidget *description = gtk_label_new(
      "Use {date}, {time}, or {datetime}. Shaula appends .png and adds a "
      "number when the generated name already exists.");
  gtk_label_set_xalign(GTK_LABEL(description), 0.0);
  gtk_label_set_wrap(GTK_LABEL(description), TRUE);
  gtk_widget_add_css_class(description, "description");
  ui->filename_template_entry = GTK_ENTRY(gtk_entry_new());
  gtk_editable_set_text(
      GTK_EDITABLE(ui->filename_template_entry),
      ui->config.filename_template != NULL ? ui->config.filename_template
                                             : "{date}-{time}");
  gtk_entry_set_placeholder_text(ui->filename_template_entry,
                                 "{date}-{time}");
  gtk_box_append(GTK_BOX(row), heading);
  gtk_box_append(GTK_BOX(row), description);
  gtk_box_append(GTK_BOX(row), GTK_WIDGET(ui->filename_template_entry));
  return row;
}

void shaula_settings_ui_append_preference_sections(ShaulaSettingsUi *ui,
                                                   GtkWidget *box) {
  GtkWidget *capture_title = gtk_label_new("Capture behavior");
  gtk_widget_add_css_class(capture_title, "section-title");
  gtk_label_set_xalign(GTK_LABEL(capture_title), 0.0);
  gtk_box_append(GTK_BOX(box), capture_title);

  const char *regions[] = {"Live", "Frozen", NULL};
  ui->region_combo = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(regions));
  gtk_drop_down_set_selected(ui->region_combo, ui->config.region_mode);
  gtk_box_append(GTK_BOX(box),
                 shaula_settings_ui_labeled_row("Region mode",
                                                GTK_WIDGET(ui->region_combo)));

  GtkWidget *after_title = gtk_label_new("After capture");
  gtk_widget_add_css_class(after_title, "section-title");
  gtk_label_set_xalign(GTK_LABEL(after_title), 0.0);
  gtk_box_append(GTK_BOX(box), after_title);

  GtkWidget *grid = gtk_grid_new();
  gtk_grid_set_column_spacing(GTK_GRID(grid), 32);
  gtk_grid_set_row_spacing(GTK_GRID(grid), 12);
  gtk_widget_set_margin_start(grid, 16);
  gtk_widget_set_margin_end(grid, 16);

  GtkWidget *h_open = gtk_label_new("Open preview");
  gtk_widget_add_css_class(h_open, "description");
  GtkWidget *h_copy = gtk_label_new("Copy to clipboard");
  gtk_widget_add_css_class(h_copy, "description");
  GtkWidget *h_save = gtk_label_new("Save automatically");
  gtk_widget_add_css_class(h_save, "description");

  gtk_grid_attach(GTK_GRID(grid), gtk_label_new(""), 0, 0, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), h_open, 1, 0, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), h_copy, 2, 0, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), h_save, 3, 0, 1, 1);

  add_matrix_row(ui, grid, 1, "Quick capture", &ui->quick_open_switch,
                 &ui->quick_copy_switch, &ui->quick_save_switch,
                 ui->config.quick_skip_preview, ui->config.quick_copy,
                 ui->config.quick_save);
  add_matrix_row(ui, grid, 2, "Area capture", &ui->area_open_switch,
                 &ui->area_copy_switch, &ui->area_save_switch,
                 ui->config.area_skip_preview, ui->config.area_copy,
                 ui->config.area_save);
  add_matrix_row(ui, grid, 3, "All screens", &ui->all_screens_open_switch,
                 &ui->all_screens_copy_switch, &ui->all_screens_save_switch,
                 ui->config.all_screens_skip_preview,
                 ui->config.all_screens_copy, ui->config.all_screens_save);

  // Also add fullscreen to matrix
  add_matrix_row(ui, grid, 4, "Fullscreen", &ui->fullscreen_open_switch,
                 &ui->fullscreen_copy_switch, &ui->fullscreen_save_switch,
                 ui->config.fullscreen_skip_preview, ui->config.fullscreen_copy,
                 ui->config.fullscreen_save);

  gtk_box_append(GTK_BOX(box), grid);

  GtkWidget *preview_title = gtk_label_new("Preview");
  gtk_widget_add_css_class(preview_title, "section-title");
  gtk_label_set_xalign(GTK_LABEL(preview_title), 0.0);
  gtk_box_append(GTK_BOX(box), preview_title);

  const char *windows[] = {
      "Auto",       "Tiling", "Floating", "Maximized", "Maximized to edges",
      "Fullscreen", NULL};
  ui->window_combo = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(windows));
  gtk_drop_down_set_selected(ui->window_combo, ui->config.window_mode);
  gtk_box_append(GTK_BOX(box),
                 shaula_settings_ui_labeled_row("Window mode",
                                                GTK_WIDGET(ui->window_combo)));

  const char *sizes[] = {"Small", "Medium", "Large", "Custom", NULL};
  ui->size_combo = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(sizes));
  gtk_drop_down_set_selected(
      ui->size_combo, shaula_settings_size_preset_for_config(&ui->config));
  gtk_box_append(GTK_BOX(box), shaula_settings_ui_labeled_row(
                                   "Preview size", GTK_WIDGET(ui->size_combo)));

  const char *positions[] = {"Centered", "Top Left", "Top Right", "Custom",
                             NULL};
  ui->position_combo = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(positions));
  gtk_drop_down_set_selected(ui->position_combo,
                             ui->config.position_preset);
  gtk_box_append(GTK_BOX(box),
                 shaula_settings_ui_labeled_row(
                     "Floating position", GTK_WIDGET(ui->position_combo)));

  ui->focused_switch = GTK_SWITCH(gtk_switch_new());
  gtk_switch_set_active(ui->focused_switch, ui->config.focused);
  gtk_box_append(GTK_BOX(box),
                 shaula_settings_ui_labeled_row(
                     "Focus preview window", GTK_WIDGET(ui->focused_switch)));

  ui->close_preview_on_save_switch = GTK_SWITCH(gtk_switch_new());
  gtk_switch_set_active(ui->close_preview_on_save_switch,
                        ui->config.close_preview_on_save);
  gtk_box_append(GTK_BOX(box),
                 labeled_description_row(
                     "Close preview on save",
                     "Close the preview window after a successful Ctrl+S save.",
                     GTK_WIDGET(ui->close_preview_on_save_switch)));

  GtkWidget *saving_title = gtk_label_new("Saving");
  gtk_widget_add_css_class(saving_title, "section-title");
  gtk_label_set_xalign(GTK_LABEL(saving_title), 0.0);
  gtk_box_append(GTK_BOX(box), saving_title);

  gtk_box_append(GTK_BOX(box), folder_row(ui));
  gtk_box_append(GTK_BOX(box), filename_template_row(ui));

  GtkWidget *notifications_title = gtk_label_new("Notifications");
  gtk_widget_add_css_class(notifications_title, "section-title");
  gtk_label_set_xalign(GTK_LABEL(notifications_title), 0.0);
  gtk_box_append(GTK_BOX(box), notifications_title);
  ui->notifications_success_switch =
      make_switch(ui, ui->config.notifications_success);
  ui->notifications_errors_switch =
      make_switch(ui, ui->config.notifications_errors);
  ui->notifications_thumbnails_switch =
      make_switch(ui, ui->config.notifications_thumbnails);
  gtk_box_append(GTK_BOX(box),
                 shaula_settings_ui_labeled_row(
                     "Show success notifications",
                     GTK_WIDGET(ui->notifications_success_switch)));
  gtk_box_append(GTK_BOX(box),
                 shaula_settings_ui_labeled_row(
                     "Show error notifications",
                     GTK_WIDGET(ui->notifications_errors_switch)));
  gtk_box_append(GTK_BOX(box),
                 shaula_settings_ui_labeled_row(
                     "Include thumbnail",
                     GTK_WIDGET(ui->notifications_thumbnails_switch)));

  g_signal_connect(ui->window_combo, "notify::selected",
                   G_CALLBACK(on_control_changed), ui);
  g_signal_connect(ui->size_combo, "notify::selected",
                   G_CALLBACK(on_control_changed), ui);
  update_dynamic_controls(ui);
}

static char *noctalia_plugin_marker_path(void) {
  const char *xdg = g_getenv("XDG_CONFIG_HOME");
  g_autofree char *root = NULL;
  if (xdg != NULL && xdg[0] != '\0')
    root = g_strdup(xdg);
  else {
    const char *home = g_getenv("HOME");
    if (home != NULL && home[0] != '\0')
      root = g_build_filename(home, ".config", NULL);
  }
  return root != NULL
             ? g_build_filename(root, "noctalia", "plugins", "shaula",
                                ".shaula-managed", NULL)
             : NULL;
}

void shaula_settings_ui_refresh_noctalia_status(ShaulaSettingsUi *ui) {
  const gboolean detected = shaula_noctalia_detected();
  g_autofree char *marker = noctalia_plugin_marker_path();
  const gboolean installed =
      marker != NULL && g_file_test(marker, G_FILE_TEST_IS_REGULAR);
  if (ui->noctalia_status_label != NULL)
    gtk_label_set_text(GTK_LABEL(ui->noctalia_status_label),
                       installed ? "Installed"
                                 : (detected ? "Available" : "Not detected"));
  if (ui->noctalia_install_button != NULL)
    gtk_widget_set_sensitive(ui->noctalia_install_button,
                             detected && !installed);
  if (ui->noctalia_remove_button != NULL)
    gtk_widget_set_sensitive(ui->noctalia_remove_button, installed);
}

static void on_noctalia_install_clicked(GtkButton *button, gpointer data) {
  (void)button;
  ShaulaSettingsUi *ui = data;
  g_autofree char *source = shaula_noctalia_plugin_source_resolve();
  ShaulaNoctaliaResult result = {0};
  ShaulaNoctaliaStatus status =
      shaula_noctalia_install(source, FALSE, &result);
  if (status != SHAULA_NOCTALIA_STATUS_OK)
    shaula_settings_ui_set_status(ui, shaula_noctalia_status_token(status),
                                  TRUE);
  else
    shaula_settings_ui_set_status(
        ui,
        result.changed ? "Noctalia integration installed."
                       : "Noctalia integration was already installed.",
        FALSE);
  shaula_noctalia_result_clear(&result);
  shaula_settings_ui_refresh_noctalia_status(ui);
}

static void on_noctalia_remove_clicked(GtkButton *button, gpointer data) {
  (void)button;
  ShaulaSettingsUi *ui = data;
  ShaulaNoctaliaResult result = {0};
  ShaulaNoctaliaStatus status = shaula_noctalia_remove(FALSE, &result);
  if (status != SHAULA_NOCTALIA_STATUS_OK &&
      status != SHAULA_NOCTALIA_STATUS_NOT_DETECTED)
    shaula_settings_ui_set_status(ui, shaula_noctalia_status_token(status),
                                  TRUE);
  else
    shaula_settings_ui_set_status(
        ui,
        result.changed ? "Noctalia integration removed."
                       : "Noctalia integration was not installed.",
        FALSE);
  shaula_noctalia_result_clear(&result);
  shaula_settings_ui_refresh_noctalia_status(ui);
}

void shaula_settings_ui_append_integrations_section(ShaulaSettingsUi *ui,
                                                    GtkWidget *box) {
  GtkWidget *integrations_title = gtk_label_new("Integrations");
  gtk_widget_add_css_class(integrations_title, "section-title");
  gtk_label_set_xalign(GTK_LABEL(integrations_title), 0.0);
  gtk_box_append(GTK_BOX(box), integrations_title);

  GtkWidget *noctalia_card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
  gtk_widget_add_css_class(noctalia_card, "settings-row");
  gtk_widget_set_margin_start(noctalia_card, 16);
  gtk_widget_set_margin_end(noctalia_card, 16);
  GtkWidget *noctalia_title = gtk_label_new("Noctalia Shell widget");
  gtk_label_set_xalign(GTK_LABEL(noctalia_title), 0.0);
  gtk_box_append(GTK_BOX(noctalia_card), noctalia_title);
  ui->noctalia_status_label = gtk_label_new("Checking…");
  gtk_label_set_xalign(GTK_LABEL(ui->noctalia_status_label), 0.0);
  gtk_widget_add_css_class(ui->noctalia_status_label, "description");
  gtk_box_append(GTK_BOX(noctalia_card), ui->noctalia_status_label);
  GtkWidget *noctalia_buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  ui->noctalia_install_button = gtk_button_new_with_label("Install widget");
  ui->noctalia_remove_button = gtk_button_new_with_label("Remove widget");
  gtk_box_append(GTK_BOX(noctalia_buttons), ui->noctalia_install_button);
  gtk_box_append(GTK_BOX(noctalia_buttons), ui->noctalia_remove_button);
  gtk_box_append(GTK_BOX(noctalia_card), noctalia_buttons);
  gtk_box_append(GTK_BOX(box), noctalia_card);

  g_signal_connect(ui->noctalia_install_button, "clicked",
                   G_CALLBACK(on_noctalia_install_clicked), ui);
  g_signal_connect(ui->noctalia_remove_button, "clicked",
                   G_CALLBACK(on_noctalia_remove_clicked), ui);
}

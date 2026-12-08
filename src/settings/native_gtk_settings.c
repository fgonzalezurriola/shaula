/* Settings window lifecycle: initial load, save/open/reset commands, CSS, and
 * form assembly. Section widgets live in settings_ui_*.c.
 */
#include "settings_ui.h"

#include "settings_niri.h"
#include "settings_process.h"

void shaula_settings_ui_set_status(ShaulaSettingsUi *ui, const char *text,
                                   gboolean is_error) {
  gtk_label_set_text(GTK_LABEL(ui->status_label), text);
  if (is_error)
    gtk_widget_add_css_class(ui->status_label, "error");
  else
    gtk_widget_remove_css_class(ui->status_label, "error");
}

static void on_save_clicked(GtkButton *button, gpointer data) {
  (void)button;
  ShaulaSettingsUi *ui = data;
  ShaulaSettingsConfig next = ui->config;
  next.column_display = g_strdup(ui->config.column_display);
  next.floating_relative_to = g_strdup(ui->config.floating_relative_to);
  next.save_folder = g_strdup(ui->config.save_folder);
  next.filename_template = g_strdup(ui->config.filename_template);
  shaula_settings_ui_read_controls(ui, &next);

  g_auto(GStrv) argv =
      shaula_settings_build_save_argv(ui->shaula_bin, &next);
  gchar *out = NULL;
  gchar *err = NULL;
  int exit_code = 1;
  shaula_settings_run_command(argv, &out, &err, &exit_code);

  if (exit_code != 0) {
    char *message =
        g_strdup_printf("%s%s", out != NULL && *out != '\0' ? out : "",
                        err != NULL && *err != '\0' ? err : "");
    shaula_settings_ui_set_status(ui,
                                  message != NULL && *message != '\0'
                                      ? message
                                      : "ERR_CONFIG_UNREADABLE: save failed",
                                  TRUE);
    g_free(message);
    g_free(out);
    g_free(err);
    shaula_settings_config_clear(&next);
    return;
  }

  shaula_settings_config_clear(&ui->config);
  ui->config = next;
  ui->config_exists = TRUE;

  gboolean niri_changed = FALSE;
  ShaulaSettingsNiriResult niri_result =
      shaula_settings_niri_rule_changed(out, &niri_changed);
  if (niri_result != SHAULA_SETTINGS_NIRI_OK)
    shaula_settings_ui_set_status(
        ui, "ERR_CONFIG_INVALID: saved, but the response was malformed.", TRUE);
  else if (niri_changed)
    shaula_settings_ui_set_status(
        ui,
        "Saved. Niri rule file changed. Reload Niri config with your "
        "normal workflow.",
        FALSE);
  else
    shaula_settings_ui_set_status(
        ui, "Saved. Niri rule was already up to date.", FALSE);
  g_free(out);
  g_free(err);
}

static void on_open_clicked(GtkButton *button, gpointer data) {
  (void)button;
  ShaulaSettingsUi *ui = data;
  if (ui->config_path == NULL) {
    shaula_settings_ui_set_status(
        ui, "ERR_CONFIG_UNREADABLE: configuration path could not be resolved.",
        TRUE);
    return;
  }
  if (!g_file_test(ui->config_path, G_FILE_TEST_EXISTS)) {
    shaula_settings_ui_set_status(ui, "Save first to create config.toml.",
                                  TRUE);
    return;
  }
  char *argv[] = {"xdg-open", ui->config_path, NULL};
  gchar *err = NULL;
  int exit_code = 1;
  shaula_settings_run_command(argv, NULL, &err, &exit_code);
  if (exit_code != 0) {
    char *message = g_strdup_printf("Could not open config file. %s",
                                    err != NULL ? err : "");
    shaula_settings_ui_set_status(ui, message, TRUE);
    g_free(message);
  }
  g_free(err);
}

static void on_reset_response(GtkDialog *dialog, int response, gpointer data) {
  ShaulaSettingsUi *ui = data;
  gtk_window_destroy(GTK_WINDOW(dialog));
  if (response != GTK_RESPONSE_ACCEPT)
    return;
  ShaulaSettingsConfig defaults;
  shaula_settings_config_init_defaults(&defaults);
  char *argv[] = {
      ui->shaula_bin,
      "config",
      "save",
      "--json",
      "--force",
      "--region-mode",
      "frozen",
      "--preview-mode",
      "floating",
      "--focused",
      "true",
      "--close-preview-on-save",
      "true",
      "--width",
      "1100",
      "--height",
      "720",
      "--default-column-display",
      "normal",
      "--floating-position",
      "centered",
      "--save-folder",
      "~/Pictures/shaula",
      "--filename-template",
      "{date}-{time}",
      NULL,
  };
  gchar *out = NULL;
  gchar *err = NULL;
  int exit_code = 1;
  shaula_settings_run_command(argv, &out, &err, &exit_code);
  if (exit_code != 0) {
    char *message =
        g_strdup_printf("%s%s", out != NULL && *out != '\0' ? out : "",
                        err != NULL && *err != '\0' ? err : "");
    shaula_settings_ui_set_status(ui,
                                  message != NULL && *message != '\0'
                                      ? message
                                      : "ERR_CONFIG_UNREADABLE: reset failed",
                                  TRUE);
    g_free(message);
    g_free(out);
    g_free(err);
    shaula_settings_config_clear(&defaults);
    return;
  }
  g_free(out);
  g_free(err);
  shaula_settings_config_clear(&ui->config);
  ui->config = defaults;
  ui->config_invalid = FALSE;
  gtk_widget_set_visible(ui->error_box, FALSE);
  gtk_widget_set_visible(ui->form_scroller, TRUE);
  shaula_settings_ui_set_status(
      ui, "Reset to defaults. Use Save to update the Niri rule.", FALSE);
}

static void on_reset_clicked(GtkButton *button, gpointer data) {
  (void)button;
  ShaulaSettingsUi *ui = data;
  GtkWidget *dialog = gtk_message_dialog_new(
      GTK_WINDOW(ui->window), GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING,
      GTK_BUTTONS_NONE, "Reset Shaula settings to defaults?");
  gtk_message_dialog_format_secondary_text(
      GTK_MESSAGE_DIALOG(dialog),
      "The current config file will be backed up before defaults are written.");
  gtk_dialog_add_button(GTK_DIALOG(dialog), "Cancel", GTK_RESPONSE_CANCEL);
  gtk_dialog_add_button(GTK_DIALOG(dialog), "Reset", GTK_RESPONSE_ACCEPT);
  g_signal_connect(dialog, "response", G_CALLBACK(on_reset_response), ui);
  gtk_window_present(GTK_WINDOW(dialog));
}

static void append_advanced_section(ShaulaSettingsUi *ui, GtkWidget *box) {
  GtkWidget *advanced_title = gtk_label_new("Advanced");
  gtk_widget_add_css_class(advanced_title, "section-title");
  gtk_label_set_xalign(GTK_LABEL(advanced_title), 0.0);
  gtk_box_append(GTK_BOX(box), advanced_title);

  ui->path_label =
      gtk_label_new(ui->config_path != NULL ? ui->config_path : "unknown");
  gtk_label_set_xalign(GTK_LABEL(ui->path_label), 1.0);
  gtk_label_set_ellipsize(GTK_LABEL(ui->path_label), PANGO_ELLIPSIZE_START);
  gtk_box_append(GTK_BOX(box),
                 shaula_settings_ui_labeled_row("Config path", ui->path_label));

  GtkWidget *advanced_buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  gtk_widget_set_margin_start(advanced_buttons, 16);
  gtk_widget_set_margin_end(advanced_buttons, 16);
  ui->open_button = gtk_button_new_with_label("Open Config File");
  ui->reset_button = gtk_button_new_with_label("Reset to Defaults");
  gtk_widget_add_css_class(ui->reset_button, "error");
  gtk_box_append(GTK_BOX(advanced_buttons), ui->open_button);
  gtk_box_append(GTK_BOX(advanced_buttons), ui->reset_button);
  gtk_box_append(GTK_BOX(box), advanced_buttons);

  g_signal_connect(ui->open_button, "clicked", G_CALLBACK(on_open_clicked), ui);
  g_signal_connect(ui->reset_button, "clicked", G_CALLBACK(on_reset_clicked),
                   ui);
}

static GtkWidget *build_form(ShaulaSettingsUi *ui) {
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 18);
  gtk_widget_add_css_class(box, "settings-form");

  shaula_settings_ui_append_shortcuts_section(ui, box);
  shaula_settings_ui_append_preference_sections(ui, box);
  shaula_settings_ui_append_integrations_section(ui, box);
  append_advanced_section(ui, box);
  return box;
}

static GtkWidget *build_error_box(void) {
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
  GtkWidget *title = gtk_label_new("ERR_CONFIG_INVALID");
  gtk_widget_add_css_class(title, "section-title");
  gtk_label_set_xalign(GTK_LABEL(title), 0.0);
  gtk_box_append(GTK_BOX(box), title);
  GtkWidget *body =
      gtk_label_new("Shaula could not parse the existing config file. Open it "
                    "to fix the issue or reset to defaults after a backup.");
  gtk_label_set_wrap(GTK_LABEL(body), TRUE);
  gtk_label_set_xalign(GTK_LABEL(body), 0.0);
  gtk_box_append(GTK_BOX(box), body);
  return box;
}

static void load_initial_state(ShaulaSettingsUi *ui) {
  (void)shaula_shortcuts_preferences_load(&ui->shortcut_preferences, NULL);
  ui->config_path = shaula_settings_resolve_config_path();
  shaula_settings_config_init_defaults(&ui->config);
  if (ui->config_path == NULL) {
    ui->config_invalid = TRUE;
    return;
  }
  char *argv[] = {ui->shaula_bin, "config", "show", "--json", NULL};
  gchar *out = NULL;
  gchar *err = NULL;
  int exit_code = 1;
  shaula_settings_run_command(argv, &out, &err, &exit_code);
  ui->config_exists = g_file_test(ui->config_path, G_FILE_TEST_EXISTS);
  if (exit_code != 0) {
    ui->config_invalid = TRUE;
    g_free(out);
    g_free(err);
    return;
  }
  char *resolved_path = shaula_settings_config_path_from_show_json(out);
  if (resolved_path != NULL) {
    g_free(ui->config_path);
    ui->config_path = resolved_path;
  }
  shaula_settings_config_from_show_json(out, &ui->config);
  g_free(out);
  g_free(err);
}

static void on_activate(GtkApplication *app, gpointer data) {
  ShaulaSettingsUi *ui = data;
  ui->app = app;
  load_initial_state(ui);

  ui->window = gtk_application_window_new(app);
  gtk_window_set_title(GTK_WINDOW(ui->window),
                       ui->setup_mode ? "Shaula Setup" : "Shaula Settings");
  gtk_window_set_default_size(GTK_WINDOW(ui->window), 680, 760);
  gtk_window_set_resizable(GTK_WINDOW(ui->window), TRUE);

  GtkWidget *titlebar = gtk_header_bar_new();
  gtk_header_bar_set_show_title_buttons(GTK_HEADER_BAR(titlebar), TRUE);
  gtk_window_set_titlebar(GTK_WINDOW(ui->window), titlebar);

  GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_widget_add_css_class(root, "settings-root");
  gtk_window_set_child(GTK_WINDOW(ui->window), root);

  ui->error_box = build_error_box();
  gtk_box_append(GTK_BOX(root), ui->error_box);

  ui->form_scroller = gtk_scrolled_window_new();
  gtk_widget_set_vexpand(ui->form_scroller, TRUE);
  gtk_box_append(GTK_BOX(root), ui->form_scroller);

  GtkWidget *center_wrapper = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_widget_set_halign(center_wrapper, GTK_ALIGN_CENTER);
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(ui->form_scroller), center_wrapper);

  ui->form_box = build_form(ui);
  gtk_widget_set_margin_top(ui->form_box, 24);
  gtk_widget_set_margin_bottom(ui->form_box, 64);
  gtk_widget_set_margin_start(ui->form_box, 24);
  gtk_widget_set_margin_end(ui->form_box, 24);
  gtk_widget_set_size_request(ui->form_box, 640, -1);
  gtk_box_append(GTK_BOX(center_wrapper), ui->form_box);

  gtk_widget_set_visible(ui->error_box, ui->config_invalid);
  gtk_widget_set_visible(ui->form_scroller, !ui->config_invalid);

  GtkWidget *footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
  gtk_widget_add_css_class(footer, "settings-footer");
  gtk_widget_set_margin_start(footer, 24);
  gtk_widget_set_margin_end(footer, 24);
  gtk_widget_set_margin_top(footer, 16);
  gtk_widget_set_margin_bottom(footer, 16);

  ui->status_label = gtk_label_new(
      ui->config_invalid ? "Open the config file or reset to defaults."
                           : "Changes apply to future preview windows.");
  gtk_label_set_wrap(GTK_LABEL(ui->status_label), TRUE);
  gtk_label_set_xalign(GTK_LABEL(ui->status_label), 0.0);
  gtk_widget_set_hexpand(ui->status_label, TRUE);
  gtk_box_append(GTK_BOX(footer), ui->status_label);

  GtkWidget *buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  gtk_widget_set_halign(buttons, GTK_ALIGN_END);
  GtkWidget *cancel_button = gtk_button_new_with_label("Cancel");
  ui->apply_button = gtk_button_new_with_label("Save");
  gtk_widget_add_css_class(ui->apply_button, "suggested-action");
  gtk_box_append(GTK_BOX(buttons), cancel_button);
  gtk_box_append(GTK_BOX(buttons), ui->apply_button);
  gtk_box_append(GTK_BOX(footer), buttons);

  gtk_box_append(GTK_BOX(root), footer);

  gtk_widget_set_sensitive(ui->apply_button, !ui->config_invalid);
  g_signal_connect_swapped(cancel_button, "clicked", G_CALLBACK(gtk_window_destroy), ui->window);
  g_signal_connect(ui->apply_button, "clicked", G_CALLBACK(on_save_clicked),
                   ui);

  shaula_settings_ui_refresh_shortcuts_status(ui);
  shaula_settings_ui_refresh_noctalia_status(ui);

  gtk_window_present(GTK_WINDOW(ui->window));
}

static void install_css(GtkApplication *app, gpointer data) {
  (void)app;
  (void)data;
  GtkCssProvider *provider = gtk_css_provider_new();
  gtk_css_provider_load_from_string(
      provider,
      ".settings-root { background: @theme_bg_color; color: @theme_fg_color; }"
      ".settings-title { font-size: 24px; font-weight: 700; padding: 18px 18px "
      "0 18px; }"
      ".section-title { font-size: 12px; font-weight: 700; margin-top: 18px; "
      "margin-bottom: 2px; text-transform: uppercase; letter-spacing: 1px; "
      "opacity: 0.7; }"
      ".settings-row { min-height: 38px; }"
      ".description { opacity: 0.72; font-size: 12px; }"
      ".shortcut-preferences-title { font-weight: 700; margin-top: 6px; }"
      ".shortcut-warning { background: rgba(245, 158, 11, 0.12); "
      "color: #f59e0b; border-left: 3px solid #f59e0b; padding: 12px; }"
      "button.suggested-action { font-weight: bold; }"
      ".error { color: @error_color; font-weight: bold; }");
  gtk_style_context_add_provider_for_display(
      gdk_display_get_default(), GTK_STYLE_PROVIDER(provider),
      GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_unref(provider);
}

int main(int argc, char **argv) {
  /* Owned by main so it outlives every widget and callback of the app run. */
  ShaulaSettingsUi ui = {0};
  shaula_shortcut_status_init(&ui.shortcuts);
  shaula_shortcut_preferences_init_defaults(&ui.shortcut_preferences);
  ui.setup_mode = argc >= 2 && g_str_equal(argv[1], "--setup");
  ui.shaula_bin = g_strdup("shaula");
  GtkApplication *app =
      gtk_application_new("dev.shaula.settings", G_APPLICATION_DEFAULT_FLAGS);
  if (app == NULL)
    return 45;
  g_signal_connect(app, "startup", G_CALLBACK(install_css), NULL);
  g_signal_connect(app, "activate", G_CALLBACK(on_activate), &ui);
  int rc = g_application_run(G_APPLICATION(app), 0, NULL);
  g_object_unref(app);
  g_free(ui.shaula_bin);
  g_free(ui.config_path);
  shaula_shortcut_status_clear(&ui.shortcuts);
  shaula_shortcut_preferences_clear(&ui.shortcut_preferences);
  shaula_settings_config_clear(&ui.config);
  return rc > 255 ? 255 : rc;
}

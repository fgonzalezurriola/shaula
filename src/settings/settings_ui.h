#ifndef SHAULA_SETTINGS_UI_H
#define SHAULA_SETTINGS_UI_H

#include <gtk/gtk.h>

#include "settings_config.h"
#include "shortcuts/shortcuts.h"

/* Private to the shaula-settings executable. main() owns the single instance
 * and every signal handler receives it through user_data.
 */
typedef struct ShaulaSettingsUi {
  GtkApplication *app;
  GtkWidget *window;
  GtkWidget *content;
  GtkWidget *error_box;
  GtkWidget *form_box;
  GtkWidget *form_scroller;
  GtkWidget *status_label;
  GtkWidget *path_label;
  GtkDropDown *region_combo;
  GtkDropDown *window_combo;
  GtkDropDown *size_combo;
  GtkDropDown *position_combo;
  GtkSwitch *focused_switch;
  GtkSwitch *close_preview_on_save_switch;
  GtkSwitch *quick_open_switch;
  GtkSwitch *quick_copy_switch;
  GtkSwitch *quick_save_switch;
  GtkSwitch *area_open_switch;
  GtkSwitch *area_copy_switch;
  GtkSwitch *area_save_switch;
  GtkSwitch *fullscreen_open_switch;
  GtkSwitch *fullscreen_copy_switch;
  GtkSwitch *fullscreen_save_switch;
  GtkSwitch *all_screens_open_switch;
  GtkSwitch *all_screens_copy_switch;
  GtkSwitch *all_screens_save_switch;
  GtkEntry *save_folder_entry;
  GtkEntry *filename_template_entry;
  GtkSwitch *notifications_success_switch;
  GtkSwitch *notifications_errors_switch;
  GtkSwitch *notifications_thumbnails_switch;
  GtkWidget *apply_button;
  GtkWidget *open_button;
  GtkWidget *reset_button;
  char *shaula_bin;
  char *config_path;
  gboolean config_exists;
  gboolean config_invalid;
  ShaulaSettingsConfig config;
  ShaulaShortcutStatus shortcuts;
  ShaulaShortcutPreferences shortcut_preferences;
  gboolean setup_mode;
  GtkWidget *shortcuts_state_label;
  GtkWidget *shortcuts_backend_label;
  GtkWidget *shortcuts_installation_label;
  GtkWidget *shortcuts_detail_label;
  GtkWidget *shortcuts_enable_button;
  GtkWidget *shortcuts_disable_button;
  GtkWidget *shortcuts_configure_button;
  GtkWidget *shortcuts_preferences_save_button;
  GtkWidget *shortcuts_preferences_reset_button;
  GtkEntry *shortcuts_preference_entries[SHAULA_SHORTCUT_COUNT];
  GtkWidget *shortcuts_repair_button;
  GtkWidget *shortcuts_recheck_button;
  GtkWidget *shortcuts_menu_button;
  GtkWidget *shortcuts_warning_box;
  GtkWidget *shortcuts_warning_label;
  GtkWidget *noctalia_status_label;
  GtkWidget *noctalia_install_button;
  GtkWidget *noctalia_remove_button;
} ShaulaSettingsUi;

/* native_gtk_settings.c */
void shaula_settings_ui_set_status(ShaulaSettingsUi *ui, const char *text,
                                   gboolean is_error);

/* settings_ui_shortcuts.c */
void shaula_settings_ui_append_shortcuts_section(ShaulaSettingsUi *ui,
                                                 GtkWidget *box);
gboolean shaula_settings_ui_refresh_shortcuts_status(ShaulaSettingsUi *ui);

/* settings_ui_sections.c */
GtkWidget *shaula_settings_ui_labeled_row(const char *label, GtkWidget *child);
void shaula_settings_ui_append_preference_sections(ShaulaSettingsUi *ui,
                                                   GtkWidget *box);
void shaula_settings_ui_append_integrations_section(ShaulaSettingsUi *ui,
                                                    GtkWidget *box);
/* Replaces the owned strings in config with the current control values. */
void shaula_settings_ui_read_controls(ShaulaSettingsUi *ui,
                                      ShaulaSettingsConfig *config);
void shaula_settings_ui_refresh_noctalia_status(ShaulaSettingsUi *ui);

#endif

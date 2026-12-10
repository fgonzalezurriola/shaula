#include "noctalia_v5.h"

#include "runtime/helper_resolution.h"
#include "runtime/process_exec.h"

#include <glib/gstdio.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>

#define PLUGIN_ID "fgonzalezurriola/shaula"
#define WIDGET_ENTRY PLUGIN_ID ":widget"
#define SOURCE_NAME "shaula"

static const char *const PLUGIN_FILES[] = {
    "plugin.toml",
    "widget.luau",
    "menu.luau",
};

static const char *const BAR_SECTIONS[] = {"start", "center", "end"};

/* Runs `noctalia msg <args...>` (NULL-terminated). Succeeds only on exit 0. */
static gboolean noctalia_msg(char **out_stdout, ...) {
  g_autoptr(GPtrArray) argv = g_ptr_array_new();
  g_ptr_array_add(argv, (gpointer) "noctalia");
  g_ptr_array_add(argv, (gpointer) "msg");
  va_list args;
  va_start(args, out_stdout);
  const char *arg = NULL;
  while ((arg = va_arg(args, const char *)) != NULL)
    g_ptr_array_add(argv, (gpointer)arg);
  va_end(args);
  g_ptr_array_add(argv, NULL);

  char *stdout_text = NULL;
  char *stderr_text = NULL;
  int exit_code = -1;
  const ShaulaProcessStatus status =
      shaula_process_run_sync((const char *const *)argv->pdata, NULL,
                              &stdout_text, &stderr_text, &exit_code);
  g_free(stderr_text);
  if (status != SHAULA_PROCESS_STATUS_OK || exit_code != 0) {
    g_free(stdout_text);
    return FALSE;
  }
  if (out_stdout != NULL)
    *out_stdout = stdout_text;
  else
    g_free(stdout_text);
  return TRUE;
}

/*
 * `config-get` prints TOML values: arrays as [ 'a', 'b' ] and strings quoted.
 * Every quoted string is returned in order.
 */
static GPtrArray *parse_quoted_strings(const char *text) {
  GPtrArray *items = g_ptr_array_new_with_free_func(g_free);
  for (const char *p = text; p != NULL && *p != '\0'; p++) {
    if (*p == '\'') {
      const char *end = strchr(p + 1, '\'');
      if (end == NULL)
        break;
      g_ptr_array_add(items, g_strndup(p + 1, (gsize)(end - p - 1)));
      p = end;
    } else if (*p == '"') {
      GString *value = g_string_new(NULL);
      for (p++; *p != '\0' && *p != '"'; p++) {
        if (*p == '\\' && p[1] != '\0')
          p++;
        g_string_append_c(value, *p);
      }
      g_ptr_array_add(items, g_string_free(value, FALSE));
      if (*p == '\0')
        break;
    }
  }
  return items;
}

static char *toml_string_array(GPtrArray *items) {
  GString *text = g_string_new("[");
  for (guint i = 0U; i < items->len; i++) {
    if (i > 0U)
      g_string_append(text, ", ");
    g_string_append_c(text, '"');
    for (const char *c = g_ptr_array_index(items, i); *c != '\0'; c++) {
      if (*c == '"' || *c == '\\')
        g_string_append_c(text, '\\');
      g_string_append_c(text, *c);
    }
    g_string_append_c(text, '"');
  }
  g_string_append_c(text, ']');
  return g_string_free(text, FALSE);
}

/* An unset path is an empty list, so a missing bar section reads as empty. */
static GPtrArray *config_get_strings(const char *path) {
  g_autofree char *text = NULL;
  if (!noctalia_msg(&text, "config-get", path, NULL))
    return g_ptr_array_new_with_free_func(g_free);
  return parse_quoted_strings(text);
}

static gboolean contains_string(GPtrArray *items, const char *value) {
  for (guint i = 0U; i < items->len; i++) {
    if (g_strcmp0(g_ptr_array_index(items, i), value) == 0)
      return TRUE;
  }
  return FALSE;
}

/*
 * Reads the "shaula" source. FALSE means no shell answered. Lines are
 * "<name> <kind> <location>"; the location may contain spaces.
 */
static gboolean read_source(char **out_location) {
  g_autofree char *text = NULL;
  if (!noctalia_msg(&text, "plugins", "source", "list", NULL))
    return FALSE;
  *out_location = NULL;
  g_auto(GStrv) lines = g_strsplit(text, "\n", -1);
  for (guint i = 0U; lines[i] != NULL; i++) {
    g_auto(GStrv) fields = g_strsplit(g_strstrip(lines[i]), " ", 3);
    if (g_strv_length(fields) == 3U &&
        g_str_equal(fields[0], SOURCE_NAME) &&
        g_str_equal(fields[1], "path")) {
      *out_location = g_strdup(fields[2]);
      break;
    }
  }
  return TRUE;
}

static gboolean plugin_enabled(void) {
  g_autoptr(GPtrArray) enabled = config_get_strings("plugins.enabled");
  return contains_string(enabled, PLUGIN_ID);
}

gboolean shaula_noctalia_v5_available(void) {
  g_autofree char *program = g_find_program_in_path("noctalia");
  return program != NULL;
}

gboolean shaula_noctalia_v5_running(void) {
  if (!shaula_noctalia_v5_available())
    return FALSE;
  g_autofree char *location = NULL;
  return read_source(&location);
}

static gboolean source_valid(const char *root) {
  if (root == NULL || root[0] == '\0')
    return FALSE;
  for (guint i = 0U; i < G_N_ELEMENTS(PLUGIN_FILES); i++) {
    g_autofree char *path =
        g_build_filename(root, "shaula", PLUGIN_FILES[i], NULL);
    if (!g_file_test(path, G_FILE_TEST_IS_REGULAR))
      return FALSE;
  }
  return TRUE;
}

/* Noctalia reads the source location as given, so it must be absolute. */
static char *absolute_source(const char *root) {
  return source_valid(root) ? g_canonicalize_filename(root, NULL) : NULL;
}

char *shaula_noctalia_v5_source_resolve(void) {
  char *resolved = absolute_source(g_getenv("SHAULA_NOCTALIA_V5_PLUGIN_SOURCE"));
  if (resolved != NULL)
    return resolved;

  g_autofree char *self = shaula_executable_current_path();
  if (self != NULL) {
    g_autofree char *bin_dir = g_path_get_dirname(self);
    g_autofree char *prefix = g_path_get_dirname(bin_dir);
    g_autofree char *installed = g_build_filename(
        prefix, "share", "shaula", "integrations", "noctalia-v5", NULL);
    resolved = absolute_source(installed);
    if (resolved != NULL)
      return resolved;
  }

  g_autofree char *repository =
      g_build_filename("integrations", "noctalia-v5", NULL);
  return absolute_source(repository);
}

gboolean shaula_noctalia_v5_installed(void) {
  g_autofree char *location = NULL;
  return shaula_noctalia_v5_available() && read_source(&location) &&
         location != NULL && plugin_enabled();
}

static char *xdg_root(const char *variable, const char *fallback) {
  const char *xdg = g_getenv(variable);
  if (xdg != NULL && xdg[0] != '\0')
    return g_strdup(xdg);
  const char *home = g_getenv("HOME");
  return home != NULL && home[0] != '\0'
             ? g_build_filename(home, fallback, NULL)
             : NULL;
}

static char *position_file(void) {
  g_autofree char *state = xdg_root("XDG_STATE_HOME", ".local/state");
  return state != NULL
             ? g_build_filename(state, "shaula", "noctalia-widget.ini", NULL)
             : NULL;
}

/* Bar names may contain characters TOML paths do not allow unquoted. */
static gboolean bar_name_usable(const char *name) {
  for (const char *c = name; *c != '\0'; c++) {
    if (!g_ascii_isalnum(*c) && *c != '-' && *c != '_')
      return FALSE;
  }
  return name[0] != '\0';
}

static gboolean entry_is_shaula(const char *entry) {
  if (g_str_equal(entry, WIDGET_ENTRY))
    return TRUE;
  /* A named instance points at its type through [widget.<name>]. */
  if (!bar_name_usable(entry))
    return FALSE;
  g_autofree char *path = g_strdup_printf("widget.%s.type", entry);
  g_autoptr(GPtrArray) type = config_get_strings(path);
  return type->len == 1U &&
         g_str_equal(g_ptr_array_index(type, 0U), WIDGET_ENTRY);
}

static gboolean set_section(const char *bar, const char *section,
                            GPtrArray *entries) {
  g_autofree char *path = g_strdup_printf("bar.%s.%s", bar, section);
  g_autofree char *value = toml_string_array(entries);
  return noctalia_msg(NULL, "config-set", path, value, NULL);
}

/*
 * Removes every Shaula entry from every bar and remembers where the first one
 * was, so the next install puts the widget back in the same place.
 */
static ShaulaNoctaliaStatus remove_from_bars(gboolean dry_run,
                                             gboolean *changed) {
  g_autoptr(GPtrArray) bars = config_get_strings("bar.order");
  gboolean recorded = FALSE;
  for (guint b = 0U; b < bars->len; b++) {
    const char *bar = g_ptr_array_index(bars, b);
    if (!bar_name_usable(bar))
      continue;
    for (guint s = 0U; s < G_N_ELEMENTS(BAR_SECTIONS); s++) {
      g_autofree char *path =
          g_strdup_printf("bar.%s.%s", bar, BAR_SECTIONS[s]);
      g_autoptr(GPtrArray) entries = config_get_strings(path);
      g_autoptr(GPtrArray) kept = g_ptr_array_new();
      for (guint i = 0U; i < entries->len; i++) {
        const char *entry = g_ptr_array_index(entries, i);
        if (!entry_is_shaula(entry)) {
          g_ptr_array_add(kept, (gpointer)entry);
          continue;
        }
        if (!recorded && !dry_run) {
          g_autofree char *file = position_file();
          g_autoptr(GKeyFile) position = g_key_file_new();
          g_key_file_set_string(position, "widget", "bar", bar);
          g_key_file_set_string(position, "widget", "section",
                                BAR_SECTIONS[s]);
          g_key_file_set_integer(position, "widget", "index", (gint)i);
          g_autofree char *parent =
              file != NULL ? g_path_get_dirname(file) : NULL;
          if (parent != NULL && g_mkdir_with_parents(parent, 0700) == 0)
            (void)g_key_file_save_to_file(position, file, NULL);
        }
        recorded = TRUE;
      }
      if (kept->len == entries->len)
        continue;
      *changed = TRUE;
      if (!dry_run && !set_section(bar, BAR_SECTIONS[s], kept))
        return SHAULA_NOCTALIA_STATUS_IPC_FAILED;
    }
  }
  return SHAULA_NOCTALIA_STATUS_OK;
}

static gboolean shown_in_any_bar(GPtrArray *bars) {
  for (guint b = 0U; b < bars->len; b++) {
    const char *bar = g_ptr_array_index(bars, b);
    if (!bar_name_usable(bar))
      continue;
    for (guint s = 0U; s < G_N_ELEMENTS(BAR_SECTIONS); s++) {
      g_autofree char *path =
          g_strdup_printf("bar.%s.%s", bar, BAR_SECTIONS[s]);
      g_autoptr(GPtrArray) entries = config_get_strings(path);
      for (guint i = 0U; i < entries->len; i++) {
        if (entry_is_shaula(g_ptr_array_index(entries, i)))
          return TRUE;
      }
    }
  }
  return FALSE;
}

/* Adds the widget where the last removal found it, else at the end of the
 * first bar. A layout without bars is left alone. */
static ShaulaNoctaliaStatus add_to_bar(gboolean dry_run, gboolean *changed) {
  g_autoptr(GPtrArray) bars = config_get_strings("bar.order");
  if (shown_in_any_bar(bars))
    return SHAULA_NOCTALIA_STATUS_OK;

  g_autofree char *file = position_file();
  g_autoptr(GKeyFile) position = g_key_file_new();
  const gboolean saved =
      file != NULL && g_key_file_load_from_file(position, file, 0, NULL);
  g_autofree char *saved_bar =
      saved ? g_key_file_get_string(position, "widget", "bar", NULL) : NULL;
  g_autofree char *saved_section =
      saved ? g_key_file_get_string(position, "widget", "section", NULL)
            : NULL;
  const gint saved_index =
      saved ? g_key_file_get_integer(position, "widget", "index", NULL) : -1;

  const char *bar = NULL;
  const char *section = "end";
  if (saved_bar != NULL && contains_string(bars, saved_bar) &&
      bar_name_usable(saved_bar)) {
    bar = saved_bar;
    for (guint s = 0U; s < G_N_ELEMENTS(BAR_SECTIONS); s++) {
      if (g_strcmp0(saved_section, BAR_SECTIONS[s]) == 0)
        section = BAR_SECTIONS[s];
    }
  } else {
    for (guint b = 0U; b < bars->len && bar == NULL; b++) {
      if (bar_name_usable(g_ptr_array_index(bars, b)))
        bar = g_ptr_array_index(bars, b);
    }
  }
  if (bar == NULL)
    return SHAULA_NOCTALIA_STATUS_OK;

  g_autofree char *path = g_strdup_printf("bar.%s.%s", bar, section);
  g_autoptr(GPtrArray) entries = config_get_strings(path);
  const guint index = bar == saved_bar && saved_index >= 0
                          ? MIN((guint)saved_index, entries->len)
                          : entries->len;
  g_ptr_array_insert(entries, (gint)index, g_strdup(WIDGET_ENTRY));
  *changed = TRUE;
  if (dry_run)
    return SHAULA_NOCTALIA_STATUS_OK;
  if (!set_section(bar, section, entries))
    return SHAULA_NOCTALIA_STATUS_IPC_FAILED;
  if (saved)
    (void)g_unlink(file);
  return SHAULA_NOCTALIA_STATUS_OK;
}

static gboolean declares_plugin_id(const char *plugin_toml) {
  g_autofree char *text = NULL;
  if (!g_file_get_contents(plugin_toml, &text, NULL, NULL))
    return FALSE;
  return g_regex_match_simple(
      "^\\s*id\\s*=\\s*[\"']" PLUGIN_ID "[\"']\\s*(#.*)?$", text,
      G_REGEX_MULTILINE, 0);
}

/*
 * A hand-placed plugin with Shaula's id overrides the "shaula" source. It moves
 * out of Noctalia's scan path, because a backup next to it would load too.
 */
static ShaulaNoctaliaStatus retire_local_copy(gboolean dry_run,
                                              ShaulaNoctaliaResult *result) {
  g_autofree char *data = xdg_root("XDG_DATA_HOME", ".local/share");
  if (data == NULL)
    return SHAULA_NOCTALIA_STATUS_OK;
  g_autofree char *local =
      g_build_filename(data, "noctalia", "plugins", "shaula", NULL);
  g_autofree char *manifest = g_build_filename(local, "plugin.toml", NULL);
  if (!declares_plugin_id(manifest))
    return SHAULA_NOCTALIA_STATUS_OK;

  g_autofree char *state = xdg_root("XDG_STATE_HOME", ".local/state");
  if (state == NULL)
    return SHAULA_NOCTALIA_STATUS_IO_FAILED;
  g_autofree char *backups = g_build_filename(state, "shaula", "backups", NULL);
  g_autofree char *backup = NULL;
  const gint64 now = (gint64)time(NULL);
  for (guint attempt = 0U; attempt < 1000U && backup == NULL; attempt++) {
    g_autofree char *name =
        attempt == 0U
            ? g_strdup_printf("noctalia-plugin-%" G_GINT64_FORMAT, now)
            : g_strdup_printf("noctalia-plugin-%" G_GINT64_FORMAT "-%u", now,
                              attempt);
    g_autofree char *candidate = g_build_filename(backups, name, NULL);
    if (!g_file_test(candidate, G_FILE_TEST_EXISTS))
      backup = g_steal_pointer(&candidate);
  }
  if (backup == NULL)
    return SHAULA_NOCTALIA_STATUS_IO_FAILED;
  if (!dry_run && (g_mkdir_with_parents(backups, 0700) != 0 ||
                   g_rename(local, backup) != 0))
    return SHAULA_NOCTALIA_STATUS_IO_FAILED;
  result->local_copy_backup = g_steal_pointer(&backup);
  return SHAULA_NOCTALIA_STATUS_OK;
}

ShaulaNoctaliaStatus shaula_noctalia_v5_install(const char *source_root,
                                                gboolean dry_run,
                                                ShaulaNoctaliaResult *result) {
  *result = (ShaulaNoctaliaResult){.detected = TRUE, .version = 5};
  g_autofree char *root = absolute_source(source_root);
  if (root == NULL)
    return SHAULA_NOCTALIA_STATUS_SOURCE_UNAVAILABLE;
  result->plugin_dir = g_build_filename(root, "shaula", NULL);

  g_autofree char *location = NULL;
  if (!read_source(&location))
    return SHAULA_NOCTALIA_STATUS_NOT_RUNNING;

  /* Re-adding a source replaces its location, e.g. after moving from a
   * ~/.local install to a package. */
  if (g_strcmp0(location, root) != 0) {
    result->source_changed = TRUE;
    if (!dry_run && !noctalia_msg(NULL, "plugins", "source", "add",
                                  SOURCE_NAME, "path", root, NULL))
      return SHAULA_NOCTALIA_STATUS_IPC_FAILED;
  }
  if (!plugin_enabled()) {
    result->enabled_changed = TRUE;
    if (!dry_run &&
        !noctalia_msg(NULL, "plugins", "enable", PLUGIN_ID, NULL))
      return SHAULA_NOCTALIA_STATUS_IPC_FAILED;
  }
  ShaulaNoctaliaStatus status = retire_local_copy(dry_run, result);
  if (status != SHAULA_NOCTALIA_STATUS_OK)
    return status;
  status = add_to_bar(dry_run, &result->bar_changed);
  if (status != SHAULA_NOCTALIA_STATUS_OK)
    return status;

  result->changed = result->source_changed || result->enabled_changed ||
                    result->bar_changed || result->local_copy_backup != NULL;
  return SHAULA_NOCTALIA_STATUS_OK;
}

ShaulaNoctaliaStatus shaula_noctalia_v5_remove(gboolean dry_run,
                                               ShaulaNoctaliaResult *result) {
  *result = (ShaulaNoctaliaResult){.detected = TRUE, .version = 5};
  g_autofree char *location = NULL;
  if (!read_source(&location))
    return SHAULA_NOCTALIA_STATUS_NOT_RUNNING;
  if (location != NULL)
    result->plugin_dir = g_build_filename(location, "shaula", NULL);

  ShaulaNoctaliaStatus status =
      remove_from_bars(dry_run, &result->bar_changed);
  if (status != SHAULA_NOCTALIA_STATUS_OK)
    return status;
  if (plugin_enabled()) {
    result->enabled_changed = TRUE;
    if (!dry_run &&
        !noctalia_msg(NULL, "plugins", "disable", PLUGIN_ID, NULL))
      return SHAULA_NOCTALIA_STATUS_IPC_FAILED;
  }
  if (location != NULL) {
    result->source_changed = TRUE;
    if (!dry_run && !noctalia_msg(NULL, "plugins", "source", "remove",
                                  SOURCE_NAME, NULL))
      return SHAULA_NOCTALIA_STATUS_IPC_FAILED;
  }
  result->changed = result->source_changed || result->enabled_changed ||
                    result->bar_changed;
  return SHAULA_NOCTALIA_STATUS_OK;
}

#define _DEFAULT_SOURCE

#include "session_env.h"

#include "process_exec.h"

#include <errno.h>
#include <glib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static ShaulaSessionEnvSource adopted_source = SHAULA_SESSION_ENV_INHERITED;

static char *socket_path_new(const char *runtime_dir, const char *name) {
  if (name == NULL || name[0] == '\0')
    return NULL;
  if (g_path_is_absolute(name))
    return g_strdup(name);
  if (runtime_dir == NULL || strchr(name, '/') != NULL)
    return NULL;
  return g_build_filename(runtime_dir, name, NULL);
}

/*
 * A socket counts only when this user owns it and something listens on it:
 * compositors that crashed or nested test sessions leave stale sockets behind.
 */
static gboolean socket_live(const char *path) {
  struct stat info;
  if (path == NULL || lstat(path, &info) != 0 || !S_ISSOCK(info.st_mode) ||
      info.st_uid != getuid())
    return FALSE;

  struct sockaddr_un address = {.sun_family = AF_UNIX};
  if (strlen(path) >= sizeof(address.sun_path))
    return FALSE;
  memcpy(address.sun_path, path, strlen(path) + 1);

  int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (fd < 0)
    return FALSE;
  int result;
  do {
    result = connect(fd, (struct sockaddr *)&address, sizeof(address));
  } while (result != 0 && errno == EINTR);
  close(fd);
  return result == 0;
}

static char *runtime_dir_new(void) {
  const char *configured = g_getenv("XDG_RUNTIME_DIR");
  if (configured != NULL && configured[0] != '\0')
    return g_strdup(configured);

  char *fallback = g_strdup_printf("/run/user/%u", (unsigned)getuid());
  struct stat info;
  if (stat(fallback, &info) == 0 && S_ISDIR(info.st_mode) &&
      info.st_uid == getuid())
    return fallback;
  g_free(fallback);
  return NULL;
}

/*
 * Parses `systemctl --user show-environment`. Values that systemd had to
 * shell-quote with $'...' are skipped: the variables read here never need it.
 */
static GHashTable *systemd_environment_new(const char *runtime_dir) {
  const char *argv[] = {"systemctl", "--user", "show-environment", NULL};
  /* systemctl --user finds the user manager through XDG_RUNTIME_DIR. */
  g_auto(GStrv) child_environment = g_environ_setenv(
      g_get_environ(), "XDG_RUNTIME_DIR", runtime_dir, FALSE);
  g_autofree char *out = NULL;
  g_autofree char *err = NULL;
  int exit_code = -1;
  if (shaula_process_run_sync(argv, (const char *const *)child_environment,
                              &out, &err, &exit_code) !=
          SHAULA_PROCESS_STATUS_OK ||
      exit_code != 0 || out == NULL)
    return NULL;

  GHashTable *table =
      g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
  g_auto(GStrv) lines = g_strsplit(out, "\n", -1);
  for (char **line = lines; *line != NULL; line++) {
    const char *equals = strchr(*line, '=');
    if (equals == NULL || equals == *line)
      continue;
    const char *value = equals + 1;
    gsize length = strlen(value);
    if (value[0] == '$')
      continue;
    if (length >= 2 && value[0] == '\'' && value[length - 1] == '\'') {
      value++;
      length -= 2;
    }
    if (memchr(value, '\'', length) != NULL)
      continue;
    g_hash_table_replace(table, g_strndup(*line, (gsize)(equals - *line)),
                         g_strndup(value, length));
  }
  return table;
}

static void set_if_unset(const char *name, const char *value) {
  if (value != NULL && value[0] != '\0' && g_getenv(name) == NULL)
    g_setenv(name, value, FALSE);
}

static gboolean adopt_from_systemd(const char *runtime_dir) {
  g_autoptr(GHashTable) environment = systemd_environment_new(runtime_dir);
  if (environment == NULL)
    return FALSE;

  const char *display = g_hash_table_lookup(environment, "WAYLAND_DISPLAY");
  g_autofree char *display_path = socket_path_new(runtime_dir, display);
  if (!socket_live(display_path))
    return FALSE;

  g_setenv("WAYLAND_DISPLAY", display, TRUE);
  const char *niri = g_hash_table_lookup(environment, "NIRI_SOCKET");
  if (niri != NULL && g_path_is_absolute(niri) && socket_live(niri))
    set_if_unset("NIRI_SOCKET", niri);
  set_if_unset("XDG_CURRENT_DESKTOP",
               g_hash_table_lookup(environment, "XDG_CURRENT_DESKTOP"));
  set_if_unset("XDG_SESSION_DESKTOP",
               g_hash_table_lookup(environment, "XDG_SESSION_DESKTOP"));
  return TRUE;
}

/* Returns the only live entry whose name matches, or NULL when there is none
 * or more than one. */
static char *only_live_socket(const char *runtime_dir, const char *prefix,
                              const char *suffix) {
  g_autoptr(GDir) dir = g_dir_open(runtime_dir, 0, NULL);
  if (dir == NULL)
    return NULL;

  char *found = NULL;
  const char *name;
  while ((name = g_dir_read_name(dir)) != NULL) {
    if (!g_str_has_prefix(name, prefix) || g_str_has_suffix(name, ".lock") ||
        (suffix != NULL && !g_str_has_suffix(name, suffix)))
      continue;
    g_autofree char *path = g_build_filename(runtime_dir, name, NULL);
    if (!socket_live(path))
      continue;
    if (found != NULL) {
      g_free(found);
      return NULL;
    }
    found = g_strdup(name);
  }
  return found;
}

static gboolean adopt_from_runtime_dir(const char *runtime_dir) {
  g_autofree char *display = only_live_socket(runtime_dir, "wayland-", NULL);
  if (display == NULL)
    return FALSE;

  g_setenv("WAYLAND_DISPLAY", display, TRUE);
  if (g_getenv("NIRI_SOCKET") == NULL) {
    /* niri names its IPC socket niri.<WAYLAND_DISPLAY>.<pid>.sock. */
    g_autofree char *prefix = g_strdup_printf("niri.%s.", display);
    g_autofree char *niri = only_live_socket(runtime_dir, prefix, ".sock");
    if (niri != NULL) {
      g_autofree char *niri_path = g_build_filename(runtime_dir, niri, NULL);
      g_setenv("NIRI_SOCKET", niri_path, FALSE);
    }
  }
  return TRUE;
}

ShaulaSessionEnvSource shaula_session_env_adopt(void) {
  if (g_getenv("WAYLAND_DISPLAY") != NULL ||
      g_getenv("SHAULA_COMPOSITOR") != NULL)
    return adopted_source;

  g_autofree char *runtime_dir = runtime_dir_new();
  if (runtime_dir == NULL)
    return adopted_source;

  if (adopt_from_systemd(runtime_dir))
    adopted_source = SHAULA_SESSION_ENV_SYSTEMD;
  else if (adopt_from_runtime_dir(runtime_dir))
    adopted_source = SHAULA_SESSION_ENV_RUNTIME_DIR;
  else
    return adopted_source;

  /* libwayland resolves a relative display name against XDG_RUNTIME_DIR. */
  set_if_unset("XDG_RUNTIME_DIR", runtime_dir);
  return adopted_source;
}

const char *shaula_session_env_source_name(void) {
  switch (adopted_source) {
  case SHAULA_SESSION_ENV_SYSTEMD:
    return "systemd";
  case SHAULA_SESSION_ENV_RUNTIME_DIR:
    return "runtime_dir";
  case SHAULA_SESSION_ENV_INHERITED:
  default:
    return "inherited";
  }
}

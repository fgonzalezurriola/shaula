#ifndef SHAULA_CONFIG_NOCTALIA_MANAGED_H
#define SHAULA_CONFIG_NOCTALIA_MANAGED_H

#include <glib.h>
#include <stdint.h>

typedef int32_t ShaulaNoctaliaStatus;
enum {
  SHAULA_NOCTALIA_STATUS_OK = 0,
  SHAULA_NOCTALIA_STATUS_NOT_DETECTED = 1,
  SHAULA_NOCTALIA_STATUS_SOURCE_UNAVAILABLE = 2,
  SHAULA_NOCTALIA_STATUS_INVALID_STATE = 3,
  SHAULA_NOCTALIA_STATUS_UNMANAGED_PLUGIN = 4,
  SHAULA_NOCTALIA_STATUS_IO_FAILED = 5,
  /* Noctalia 5 is installed but no shell answers `noctalia msg`. */
  SHAULA_NOCTALIA_STATUS_NOT_RUNNING = 6,
  /* A running Noctalia 5 rejected a `noctalia msg` change. */
  SHAULA_NOCTALIA_STATUS_IPC_FAILED = 7,
};

typedef struct {
  gboolean detected;
  /* 4 for the Quickshell shell (JSON state), 5 for the native shell. */
  int version;
  gboolean changed;
  /* Noctalia 4 only. */
  gboolean plugin_files_changed;
  gboolean plugins_json_changed;
  gboolean settings_json_changed;
  gboolean plugins_json_skipped;
  gboolean settings_json_skipped;
  /* Noctalia 5 only. */
  gboolean source_changed;
  gboolean enabled_changed;
  gboolean bar_changed;
  /* Where a hand-placed copy of the plugin was moved, if one was. */
  char *local_copy_backup;
  char *plugin_dir;
} ShaulaNoctaliaResult;

void shaula_noctalia_result_clear(ShaulaNoctaliaResult *result);

/*
 * Which Noctalia to integrate with: 5 or 4, or 0 when neither is present. A
 * running shell wins, then an installed `noctalia` executable (5), then
 * Noctalia 4 state under XDG_CONFIG_HOME. SHAULA_NOCTALIA_VERSION=4|5 forces
 * the choice.
 */
int shaula_noctalia_version(void);

/* Resolve the distributed immutable plugin payload for the detected version.
 * The returned path is owned. */
char *shaula_noctalia_plugin_source_resolve(void);

gboolean shaula_noctalia_detected(void);

/* TRUE when the integration for the detected version is in place. */
gboolean shaula_noctalia_installed(void);

/*
 * Install/remove the integration for the detected version. Noctalia 4: the
 * Shaula-owned plugin directory and matching JSON state. Existing JSON is
 * validated before mutation; changed files are backed up and atomically
 * replaced. An unmarked plugin directory is never overwritten or removed.
 * Noctalia 5: see noctalia_v5.h.
 */
ShaulaNoctaliaStatus
shaula_noctalia_install(const char *source_dir, gboolean dry_run,
                         ShaulaNoctaliaResult *result);
ShaulaNoctaliaStatus shaula_noctalia_remove(gboolean dry_run,
                                            ShaulaNoctaliaResult *result);

const char *shaula_noctalia_status_token(ShaulaNoctaliaStatus status);

/* A sentence for people, e.g. in Settings. */
const char *shaula_noctalia_status_message(ShaulaNoctaliaStatus status);

#endif

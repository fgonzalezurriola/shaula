#ifndef SHAULA_CONFIG_NOCTALIA_V5_H
#define SHAULA_CONFIG_NOCTALIA_V5_H

#include "noctalia_managed.h"

/*
 * Noctalia 5 integration. Noctalia 5 merges every .toml file in
 * ~/.config/noctalia and replaces arrays wholesale, so Shaula never writes
 * those files. All
 * changes go through `noctalia msg`, which stores them in Noctalia's own
 * ~/.local/state/noctalia/settings.toml layer. That requires a running shell;
 * otherwise install and remove return SHAULA_NOCTALIA_STATUS_NOT_RUNNING.
 */

/* TRUE when the `noctalia` executable is on PATH. Noctalia 4 ships no such
 * executable; it runs as `qs -c noctalia-shell`. */
gboolean shaula_noctalia_v5_available(void);

/* TRUE when `noctalia msg` reaches a shell on this Wayland display. */
gboolean shaula_noctalia_v5_running(void);

/* Resolves the absolute directory that holds shaula/plugin.toml. Owned. */
char *shaula_noctalia_v5_source_resolve(void);

/* TRUE when the "shaula" plugin source is registered and the plugin enabled. */
gboolean shaula_noctalia_v5_installed(void);

/*
 * Registers source_root as the "shaula" path source, enables the plugin, and
 * adds its widget to a bar unless one already shows it. A hand-placed copy
 * with the same plugin id in ~/.local/share/noctalia/plugins/shaula would
 * shadow the source, so it moves to ~/.local/state/shaula/backups/.
 */
ShaulaNoctaliaStatus shaula_noctalia_v5_install(const char *source_root,
                                                gboolean dry_run,
                                                ShaulaNoctaliaResult *result);

/* Removes the widget from every bar, disables the plugin, and removes the
 * source. The widget position is kept for the next install. */
ShaulaNoctaliaStatus shaula_noctalia_v5_remove(gboolean dry_run,
                                               ShaulaNoctaliaResult *result);

#endif

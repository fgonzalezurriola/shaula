#ifndef SHAULA_RUNTIME_SESSION_ENV_H
#define SHAULA_RUNTIME_SESSION_ENV_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
  /* WAYLAND_DISPLAY was already set, or nothing usable was found. */
  SHAULA_SESSION_ENV_INHERITED = 0,
  /* Taken from the systemd user manager, which most session launchers fill. */
  SHAULA_SESSION_ENV_SYSTEMD = 1,
  /* The only live Wayland socket of this user in XDG_RUNTIME_DIR. */
  SHAULA_SESSION_ENV_RUNTIME_DIR = 2,
} ShaulaSessionEnvSource;

/*
 * Fills in the graphical-session variables of a process that was started
 * outside the desktop session: an agent host or terminal multiplexer started
 * before login, an ssh shell, a systemd service. Without them every Wayland
 * command fails with ERR_UNSUPPORTED_COMPOSITOR even though the user's session
 * is running.
 *
 * Runs only when WAYLAND_DISPLAY is unset (an empty value is an explicit
 * choice) and SHAULA_COMPOSITOR is unset (tests and overrides stay
 * deterministic). A display is adopted only when its socket belongs to this
 * user and accepts a connection; with several live sockets and no systemd
 * answer it gives up rather than guess. NIRI_SOCKET, XDG_CURRENT_DESKTOP and
 * XDG_SESSION_DESKTOP are filled only when unset.
 *
 * Calls setenv(), so it must run before any thread starts. Child processes
 * inherit the adopted values.
 */
ShaulaSessionEnvSource shaula_session_env_adopt(void);

/* Where the current WAYLAND_DISPLAY came from: "inherited", "systemd" or
 * "runtime_dir". */
const char *shaula_session_env_source_name(void);

#ifdef __cplusplus
}
#endif

#endif

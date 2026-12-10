# Shaula v0.1.13

This release adds the Noctalia 5 bar integration and lets Shaula find the
user's Wayland session from shells that started outside it, such as AI agent
hosts.

## Noctalia 5

- `shaula setup --noctalia` detects Noctalia 5 (`noctalia`) and Noctalia 4
  (`noctalia-shell`), preferring whichever is running.
- On Noctalia 5 it registers the packaged plugin directory as a plugin source,
  enables the plugin, and adds the camera widget to the bar through
  `noctalia msg`. It never writes Noctalia's TOML files, so the user's plugin
  list and bar layout stay intact. See ADR-0006.
- Packaged plugin updates reach the bar without copying files or restarting
  Noctalia.
- A hand-placed copy of the plugin, which would override the packaged one, is
  moved to `~/.local/state/shaula/backups/`.
- `--remove --noctalia` remembers the widget's bar position, and setup puts it
  back there.
- When Noctalia 5 is not running, setup skips the integration and says how to
  finish it.
- Requires Noctalia 5.4 or newer (plugin API 42). Noctalia 4 support is
  unchanged.

## Wayland session discovery

- Commands run from a shell without `WAYLAND_DISPLAY` (an agent host or
  terminal multiplexer started before login, ssh, a systemd service) used to
  fail with `ERR_UNSUPPORTED_COMPOSITOR`. Shaula now takes the session from the
  systemd user manager, or uses the user's only live Wayland socket, and fills
  `NIRI_SOCKET` and the desktop names when they are missing.
- Stale sockets are skipped. With several live sessions and no systemd answer,
  Shaula does not guess.
- `shaula doctor --json` reports where the session came from in
  `.wayland.source`, and the Noctalia version in `.noctalia.version`.

## Development

- `./dev` no longer starts Noctalia 4 next to a running Noctalia 5.

## Packaging

The AUR packages list `noctalia` as an optional dependency for the Noctalia 5
integration.

## Validation

The Noctalia 5 integration was checked on Noctalia 5.6.0 in an isolated nested
Niri session (install, repeat, removal, restoring the widget position, and a
stopped Noctalia) and by installing it on a real Niri session, where it replaced
a hand-placed copy without a restart. The menu panel was not opened in the
isolated session; its code is the port already in use on the real session.
Session discovery was checked from a T3 Code shell without `WAYLAND_DISPLAY`,
through systemd and through the runtime directory, with a headless fullscreen
capture. GNOME and KDE desktop journeys remain unvalidated.

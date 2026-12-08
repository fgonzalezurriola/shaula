# Shaula v0.1.11

This release makes captures faster, lets scripts and AI agents drive the CLI,
and fixes several Preview, overlay, and notification bugs.

## Scripts and agents

- `shaula --skills` prints an installable `SKILL.md` that teaches an agent the
  CLI. `--help` and `--version` are also available.
- `--headless` captures to a file with no Preview, clipboard, notification, or
  history. Area and Quick captures need `--geometry` in this mode. Portal
  capture does not support it and returns `ERR_CAPTURE_MODE_UNSUPPORTED`.
- `--output-name`, `--geometry`, `--no-copy`, `--no-save`, and `--no-notify`
  control a single capture. JSON results report a measured `latency_ms`.
- `shaula clipboard import-image` reads the real clipboard through `wl-paste`.

## Faster captures

Measured on one 1080p output:

- The frozen overlay background is ready in 26 ms, down from 249 ms. This needs
  grim 1.4 or newer.
- A 1900x1000 crop takes 79 ms, down from 666 ms.

## Fixes

- Shortcuts, the launcher, and the desktop entry follow the "save to folder"
  setting. They used to save every capture.
- Live region selection works on any monitor layout.
- Notification toggles and the Preview window size from Settings apply again.
- Enter in Preview copies the edited image. Copying after a save and an undo
  exports the visible image.
- Failed captures show a notification.
- Temporary file cleanup no longer touches `/tmp/capture-*.png` files from other
  applications.
- A relative `--output` path is resolved to an absolute path.
- Hyprland captures detect the focused output. When detection fails, Shaula
  captures all outputs.

## Other changes

- Capture history is stored in the XDG state directory with numeric ids.
- Shaula keeps the five newest backups of each configuration file it edits.
- The capture session lock uses `flock`, so a crash cannot leave it held.
- `shaula-clipboard-provider` is removed. `wl-copy` publishes the clipboard.

GNOME and KDE interactive capture and shortcut validation remains pending.

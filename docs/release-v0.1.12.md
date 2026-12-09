# Shaula v0.1.12

This release makes Shaula start on any Wayland desktop that offers a way to
capture the screen. v0.1.11 refused Ubuntu's GNOME session, COSMIC, Cinnamon,
Pantheon, Budgie, XFCE, and LXQt because it did not recognize their names.

## Capture route

- Shaula asks the compositor which protocols it offers. It uses `grim` and its
  own area selector where the compositor allows screen capture and overlays
  (Niri, Sway, Hyprland, labwc, Wayfire, COSMIC). Elsewhere it uses the desktop
  Screenshot portal (GNOME, KDE Plasma).
- Fullscreen captures the active output on any compositor that can report it,
  not only on Niri, Sway, and Hyprland.
- Portal desktops can capture all screens. Fullscreen on KDE is cropped to the
  active output. GNOME with several monitors captures all of them and warns
  with `focused_output_unavailable`.
- Portal captures no longer leave a copy in the Pictures folder.
- Global shortcuts work on GNOME, which requires an application id.
- `shaula explore` lists outputs on every compositor. Windows and workspaces
  are still Niri-only, with the `explore_windows_unavailable` warning elsewhere.

## Fixes

- The overlay's Capture button was unreadable with the default GTK theme.
- `shaula setup` puts the Noctalia bar widget back where it was, with its
  options, after a removal.
- Shortcut labels read `Ctrl+Shift+1` instead of the portal's raw trigger text.
- The shortcut provider no longer floods the log with GLib warnings.

## Packaging

Building from source needs `wayland-protocols`.

## Validation

Checked in a headless lab with Sway, labwc, Wayfire, Hyprland, COSMIC, river,
KWin 6.8, GNOME Shell 51, and Weston, and on a real Niri session. The KDE area
picker and shortcut approval, and every journey on a full GNOME or KDE desktop,
remain unvalidated.

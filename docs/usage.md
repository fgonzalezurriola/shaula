# Shaula usage guide

This guide covers capture routes, graphical workflows, setup flags, headless automation, and development commands. For configuration keys and `[effects]`, see [spec/configuration.md](../spec/configuration.md). For Preview annotation tools, see [docs/preview-tools.md](preview-tools.md).

## Capture routes and clipboard

Shaula asks the compositor what it supports and picks a working route automatically:

- **Native route (`grim` + Shaula overlay):** used on compositors that allow screen capture and layer-shell overlays, including Niri, Sway, Hyprland, labwc, Wayfire, and COSMIC.
- **Portal route (XDG Screenshot portal):** used on GNOME, KDE Plasma, and other Wayland desktops. Portal-based area capture uses the desktop's own picker and does not open Shaula's overlay.

Copied images and text are published through `wl-copy` so clipboard contents stay available after the CLI or Preview process exits.

## Installer and Arch packages

The curl installer verifies the full release archive before modifying user files, installs under `~/.local`, validates the active capture route, and runs interactive setup when a terminal is available. Missing host components are reported in red. It never runs `sudo`, installs system packages, or selects a desktop portal implementation.

On Arch Linux / CachyOS, `shaula` and `shaula-bin` declare linked libraries, `wl-clipboard`, and the desktop portal framework. `grim` is optional and enables the native Niri/wlroots route. Niri and Noctalia integrations are optional.

Optional fonts used by Preview:

```bash
paru -S ttf-geist ttf-excalifont
```

## Graphical use

The desktop entry runs `shaula launch`, which opens the compact capture menu. From a terminal, `shaula`, `shaula menu`, `shaula launch`, and the compatibility alias `shaula run` open the same menu (`launch` is the stable desktop-entry command).

The menu provides Quick Capture, Capture Area, Capture Fullscreen, Capture All Screens, and Settings. These actions work even when global shortcuts are disabled, declined, or unsupported.

Open Settings directly:

```bash
shaula settings
```

### Native overlay controls

Inside Shaula's native Quick/Area overlay:

- `Enter`: follow the configured after-capture flow.
- `Ctrl+C`: capture and copy without opening Preview.
- `Ctrl+S`: capture and save without opening Preview.

### Preview editor

Preview supports Copy, Save, Save As, and Done. Saved screenshots default to `~/Pictures/shaula` as `YYYYMMDD-HHMMSS.png`, appending `-2`, `-3`, and so on when a filename already exists.

`Ctrl+Shift+V` (also available as **Paste text/image**) reads the system clipboard through GTK/GDK and inserts text or an image onto the canvas.

## Shortcuts and `shaula setup`

Interactive setup asks whether to enable the default `Ctrl+Shift+1` through `Ctrl+Shift+4` bindings:

```text
Enable Ctrl+Shift+1–4 capture shortcuts? [Y/n]
```

Press Enter to accept, answer `n`, or pass `--no-shortcuts` to opt out. Declining shortcuts is remembered, and setup and removal are idempotent and symmetrical.

Shaula uses the XDG GlobalShortcuts portal first. Portal desktops may show an approval dialog or assign different bindings, which remain authoritative in status labels. When the portal is unavailable on Niri, setup backs up `config.kdl` and writes a managed keybinding block, reloading the live config when IPC is available. Settings can replace each preferred binding with another unique combination such as `Ctrl+Alt+P` or `Super+F8`.

Explicit `shaula setup` flags:

```bash
shaula setup
shaula setup --yes
shaula setup --shortcuts
shaula setup --no-shortcuts
shaula setup --niri
shaula setup --no-niri
shaula setup --noctalia
shaula setup --no-noctalia
shaula setup --no-integrations
shaula setup --remove
shaula setup --dry-run
```

`--noctalia` supports Noctalia 4 and 5. On Noctalia 5 it registers Shaula's plugin as a plugin source, enables it, and adds the camera button to the bar via `noctalia msg`, so Noctalia must be running. It never edits files under `~/.config/noctalia`.

## Command-line reference

```bash
shaula capture quick --json
shaula capture area --json
shaula capture fullscreen --json
shaula capture all-screens --json
shaula settings --json
shaula shortcuts status --json
shaula explore --json --brief
```

Run `shaula --help` for all commands and flags, and `shaula --version` for the installed version.

### Headless captures for scripts and agents

Pass `--headless` for non-interactive captures:

```bash
shaula capture fullscreen --json --headless --output /tmp/screen.png
```

`--headless` opens no windows, shows no notification, plays no capture effect, and leaves the clipboard, screenshots folder, capture history, and recent-captures cache untouched. Pass `--copy` or `--save` to opt back in.

Deterministic error behavior with `--headless`:

- `--preview`, or `capture area` / `capture quick` without `--geometry`, fails with `ERR_CLI_USAGE`.
- The portal backend fails with `ERR_CAPTURE_MODE_UNSUPPORTED` because the desktop may show an interactive prompt.

On the native `grim` backend, you can also target a single monitor or an explicit region without opening the overlay:

```bash
shaula capture fullscreen --output-name DP-1 --json --headless --output /tmp/dp1.png
shaula capture area --geometry "0,0 800x600" --json --headless --output /tmp/region.png
```

Install the agent skill:

```bash
mkdir -p ~/.agents/skills/shaula && shaula --skills > ~/.agents/skills/shaula/SKILL.md
```

## Development commands

```bash
./dev check                       # build and run tests
./dev release                     # build optimized release binaries
./dev install                     # build and install the current checkout
./dev capture                     # run live area capture
./dev all                         # capture all screens
./dev noctalia-load               # install the Noctalia widget only
./dev run capabilities list --json
```

`./dev noctalia-load` changes only Noctalia user state and restarts Noctalia; it does not perform a full application install.

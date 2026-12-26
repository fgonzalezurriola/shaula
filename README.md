The purpose of this project was to see if I could vibe code an app in a language that I don't know, but eventually I deleted all the Zig code because Zig sucks. Now it's too late to read the code, this app now accomplishes everything I need. 

# Shaula

Shaula captures, annotates, saves, and copies screenshots on Wayland.

It chooses a working capture route automatically:

- Compositors that let clients capture the screen and draw overlays use `grim`
  and Shaula's own area selector. Niri, Sway, Hyprland, labwc, Wayfire, and
  COSMIC work this way.
- GNOME, KDE Plasma, and other Wayland desktops use the desktop Screenshot portal
  and its interactive picker.
- Shaula asks the compositor what it supports, so the desktop's name does not
  matter.
- Installation stops with an actionable error rather than installing a broken
  application when neither route is available.

Users do not choose a clipboard or global-shortcut backend. Shaula publishes
copied images and text through the required `wl-copy` runtime so selections remain
available after the initiating CLI or Preview process exits. Setup enables the
recommended `Ctrl+Shift+1–4` capture shortcuts by default unless the user opts
out. Shaula uses the standard XDG GlobalShortcuts portal first. When that portal
is not viable on Niri, installation adds a managed Niri keybinding block after
backing up the existing config. The universal menu remains the fallback
everywhere.

[![Shaula demo](docs/assets/shaula-demo.gif)](docs/assets/demo-readme.mp4)

## Current release

The latest stable release is **v0.1.13**. See
[`docs/release-v0.1.13.md`](docs/release-v0.1.13.md) for that release's highlights
and validation notes.

## Installation

Run the normal installer from an active Wayland desktop session:

```bash
curl -fsSL https://raw.githubusercontent.com/fgonzalezurriola/shaula/master/scripts/install.sh | sh
```

The installer verifies the complete release before changing user files, installs
under `~/.local`, validates the current capture route, and runs optional setup
interactively when a terminal is available. Required host components are checked
before installation and important missing components are reported in red. It
never invokes `sudo`, installs system packages, or chooses a desktop portal
implementation.

### Default capture shortcuts

Interactive setup enables these recommended shortcuts by default. Press Enter at
the `[Y/n]` prompt to accept them, answer `n`, or pass `--no-shortcuts` to opt out.
Desktops using the Global Shortcuts portal may display an approval dialog or
assign different bindings.

| Shortcut | Action |
| --- | --- |
| `Ctrl+Shift+1` | Quick capture |
| `Ctrl+Shift+2` | Capture area |
| `Ctrl+Shift+3` | Capture fullscreen |
| `Ctrl+Shift+4` | Capture all screens |

Settings can replace each preferred binding with a unique combination such as
`Ctrl+Alt+P`, `Super+F8`, or `Ctrl+Shift+1`. Portal desktops may approve a
different mapping, which remains authoritative in status labels. On Niri,
Shaula conflict-checks the configured bindings, rewrites the backed-up managed
configuration block, and reloads the live config when IPC is available.

Uninstall:

```bash
curl -fsSL https://raw.githubusercontent.com/fgonzalezurriola/shaula/master/scripts/install.sh | sh -s -- --uninstall
```

### Arch Linux / CachyOS

```bash
paru -S shaula      # or: paru -S shaula-bin
shaula setup
```

The packages declare linked application libraries, `wl-clipboard`, and the
desktop portal framework. `grim` is optional and enables the native
Niri/wlroots route. Pacman installs declared dependencies automatically, and the
package hook prints an important red warning when no capture route can be
detected. Niri and Noctalia remain optional integrations.

Optional fonts:

```bash
paru -S ttf-geist ttf-excalifont
```

## Graphical use

The normal application-menu entry runs `shaula launch`, which always opens the
compact capture menu. Global shortcuts are optional and appear first in Settings;
the menu remains available on desktops where automatic shortcuts are unsupported.
From a terminal, `shaula`, `shaula menu`, `shaula launch`, and the compatibility
alias `shaula run` open that same menu; `launch` remains the stable desktop-entry
command.

The application menu exposes actions for Quick Capture, Capture Area, Capture
Fullscreen, Capture All Screens, and Settings. These actions invoke the capture
commands directly and remain available when automatic global shortcuts are
disabled, declined, or unsupported.

Open Settings directly with:

```bash
shaula settings
```

## Command-line use

```bash
shaula capture quick --json
shaula capture area --json
shaula capture fullscreen --json
shaula capture all-screens --json
shaula settings --json
shaula shortcuts status --json
shaula explore --json --brief
```

`shaula --help` lists every command and capture flag, and `shaula --version`
prints the installed version.

Scripts and AI agents should capture with `--headless`:

```bash
shaula capture fullscreen --json --headless --output /tmp/screen.png
```

It opens no windows, shows no notification, and leaves the clipboard,
screenshots folder, capture history, and recent-captures cache alone. Add
`--copy` or `--save` to opt back in. `--headless` never waits for a person:
`--preview`, or area and quick capture without `--geometry`, returns
`ERR_CLI_USAGE`, and the portal route returns `ERR_CAPTURE_MODE_UNSUPPORTED`
because the desktop may show a prompt.

Add `--output-name <OUTPUT>` to capture one monitor, or use
`capture area --geometry "X,Y WxH"` to capture a region without the overlay.
These options need the native Niri/wlroots route. Install the agent skill with:

```bash
mkdir -p ~/.agents/skills/shaula && shaula --skills > ~/.agents/skills/shaula/SKILL.md
```

Native Niri/wlroots area capture uses Shaula's overlay. Portal-based area capture
uses the desktop's picker directly and does not launch Shaula's overlay.

Preview supports Copy, Save, Save As, and Done. Saved screenshots default to
`~/Pictures/shaula` and use `YYYYMMDD-HHMMSS.png`, adding `-2`, `-3`, and so on
when necessary. `Ctrl+Shift+V`, also available as **Paste text/image**, reads the
system clipboard through GTK/GDK and inserts text or an image into the canvas.

Inside Shaula's native Quick/Area overlay:

- `Enter` follows the configured capture flow.
- `Ctrl+C` captures and copies without opening Preview.
- `Ctrl+S` captures and saves without opening Preview.

`shaula setup` remains available for terminal users and automation. Its normal
shortcut question is backend-independent:

```text
Enable Ctrl+Shift+1–4 capture shortcuts? [Y/n]
```

Explicit generic flags are available:

```bash
shaula setup
shaula setup --shortcuts
shaula setup --no-shortcuts
shaula setup --niri
shaula setup --noctalia
shaula setup --remove
```

`--noctalia` supports Noctalia 4 and 5. On Noctalia 5 it registers Shaula's
plugin as a plugin source, enables it, and adds the camera button to the bar
through `noctalia msg`, so Noctalia must be running. It never edits your
`~/.config/noctalia` files.

Declining shortcuts is remembered. Shortcut setup and removal are idempotent and
symmetrical. If the XDG GlobalShortcuts portal is unavailable, setup falls back
to a backed-up managed Niri block when Niri is detected. Other desktops retain
the Shaula menu and desktop actions without global shortcuts.

## Development

Requirements:

- [Blood](https://github.com/anomalyco/blood) 0.0.22, on `PATH` or in
  `~/.blood/bin`. On x86-64 it needs a processor with AVX2; the Shaula release
  it builds does not. `scripts/install-blood.sh PREFIX` unpacks it.
- Clang 16 or newer and lld
- Meson and Ninja
- `jq` and `rsvg-convert`
- GTK 4.12 or newer and gtk4-layer-shell development packages

Build and test:

```bash
./dev check
./dev release
```

Useful development commands:

```bash
./dev install
./dev capture
./dev all
./dev noctalia-load
./dev run capabilities list --json
```

`./dev noctalia-load` changes only Noctalia user state and reloads Noctalia; it
does not perform a full application install.

## Support

<a href="https://ko-fi.com/fgonzalezurriola">
  <img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Support me on Ko-fi">
</a>

## License

MIT License. See [LICENSE](LICENSE).

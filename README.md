<div align="center">
  <img src="src/preview/icons/hicolor/scalable/apps/shaula.svg" width="96" alt="Shaula icon">
  <h1>Shaula</h1>
  <p>Capture, annotate, save, and copy screenshots on Wayland.</p>
  <p>
    <a href="#install">Install</a> ·
    <a href="#shortcuts">Shortcuts</a> ·
    <a href="#command-line">CLI</a> ·
    <a href="docs/usage.md">Usage guide</a> ·
    <a href="spec/configuration.md">Configuration</a>
  </p>
</div>

<p align="center">
  <a href="docs/assets/demo-readme.mp4">
    <img src="docs/assets/shaula-demo.gif" width="840" alt="Shaula capture and annotation demo">
  </a>
</p>

## Install

Run the installer from an active Wayland desktop session:

```bash
curl -fsSL https://raw.githubusercontent.com/fgonzalezurriola/shaula/master/scripts/install.sh | sh
```

Or on Arch Linux / CachyOS:

```bash
paru -S shaula      # or: paru -S shaula-bin
shaula setup
```

To uninstall what the script installed:

```bash
curl -fsSL https://raw.githubusercontent.com/fgonzalezurriola/shaula/master/scripts/install.sh \
  | sh -s -- --uninstall
```

The latest stable release is **v0.1.13** ([release notes](docs/release-v0.1.13.md)), which is written in C. The code here is its rewrite in [Blood](docs/adr/0007-rewrite-in-blood.md), not released yet.

## What it does

- **Automatic capture route.** Uses `grim` and Shaula's own overlay on Niri, Sway, Hyprland, labwc, Wayfire, and COSMIC, and falls back to the XDG Screenshot portal on GNOME, KDE Plasma, and other Wayland desktops.
- **Persistent clipboard.** Publishes copied images and text through `wl-copy` so they remain available after Shaula exits.
- **Capture effect (next release).** A needle of light for areas and a flash for whole screens, with sound, after Shaula's magic in Re:Zero. Settings can lower the volume or turn off the sound, the flash, or all of it.
- **Preview editor.** Annotate, crop, paste text or images (`Ctrl+Shift+V`), copy, and save to `~/Pictures/shaula`.

<p align="center">
  <img src="docs/assets/shaula-preview.png" width="840" alt="Shaula Preview annotation editor">
</p>

## Shortcuts

Interactive setup enables these bindings by default (opt out with `--no-shortcuts` or customize them in Settings):

| Shortcut | Action |
| --- | --- |
| `Ctrl+Shift+1` | Quick capture |
| `Ctrl+Shift+2` | Capture area |
| `Ctrl+Shift+3` | Capture fullscreen |
| `Ctrl+Shift+4` | Capture all screens |

Shaula uses the XDG GlobalShortcuts portal first, falls back to a managed Niri config block on Niri, and always keeps the desktop capture menu (`shaula launch`) available.

## Command line

```bash
shaula capture area --json
shaula settings
shaula explore --json --brief
```

For scripts and AI agents, use `--headless` (no windows, no notification, no clipboard or history side effects):

```bash
shaula capture fullscreen --json --headless --output /tmp/screen.png
```

`shaula --help` lists every command and flag, and `shaula --skills` prints a skill for AI agents. The [usage guide](docs/usage.md) shows how to install it and how to capture one monitor or region.

## Documentation

- [Usage guide](docs/usage.md): capture routes, overlay keys, `shaula setup`, Noctalia, and headless errors
- [Preview tools](docs/preview-tools.md): annotation tools and canvas behavior
- [Configuration](spec/configuration.md): `config.toml`, Niri window rules, and `[effects]`
- [Blood rewrite ADR](docs/adr/0007-rewrite-in-blood.md): architecture and measurements for the Blood rewrite

## Development

Requirements: [Blood](https://github.com/anomalyco/blood) 0.0.22 (`scripts/install-blood.sh PREFIX`), Clang 16+, lld, Meson, Ninja, `jq`, `rsvg-convert`, GTK 4.12+, and `gtk4-layer-shell`.

```bash
./dev check
./dev release
```

## Background

The purpose of this project was to see if I could vibe code an app in a language that I don't know, but eventually I deleted all the Zig code because Zig sucks. Now it's too late to read the code, this app now accomplishes everything I need.

## Support

<a href="https://ko-fi.com/fgonzalezurriola">
  <img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Support me on Ko-fi">
</a>

## License

MIT License. See [LICENSE](LICENSE).

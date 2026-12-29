# Shaula v0.2.0

This release rewrites Shaula from C into Blood 0.0.22, adds a post-capture
magic effect with sound and Settings controls, introduces a new scorpion-tail
application icon, and trims the README into a short landing page.

## Rewrite in Blood

- All production and unit-test code is now written in Blood 0.0.22 (ADR-0007),
  keeping the existing CLI commands, JSON contract (`1.0.0`), `ERR_*` codes,
  exit statuses, configuration, and helper protocols.
- The seven installed commands are hardlinked to two multi-call binaries:
  `shaula` (CLI, shortcut provider, portal helper; links only `libc` and
  `libm`) and `shaula-preview` (Preview, overlay, Settings, launcher).
- `shaula-crop-image` is removed; frozen-region cropping now runs directly
  inside `shaula`.
- Preview caches the scaled screenshot between frames and draws toolbar icons
  lazily by group.
- Uninstalling without a release manifest now also removes `shaula-launcher`.

## Capture effect and glowing selection border

- After an area or quick capture, Shaula draws a pink-lilac firing circle
  beside the region, fires a white-and-blue needle of light at its center, and
  lights the captured area inside a matching pink-lilac glowing border.
- Fullscreen and `all-screens` captures (and areas that leave no room beside
  them) play a targeting sight, a distant glint, and one quick white flash.
- Both live and frozen area selectors now outline the selection rectangle with
  the same white core and outer pink-lilac halo, clipped outside the crop.
- Bundled Ogg sound effects (`snipe.ogg` and `burst.ogg`) play through
  `pw-play` or `paplay` at 50% default volume and can be replaced in
  `~/.config/shaula/sounds/`.
- Settings now includes a dedicated **Capture effect** section to toggle the
  animation, the flash, sound, volume (`0` to `100`), area vs. fullscreen
  targets, and a live **Try it** preview.
- `--headless` captures and contract scripts never trigger the effect, and
  starting a new capture stops any effect still playing so it never contaminates
  an image.

## Icon and documentation

- Replaced the application icon with a vector scorpion-tail mark around a spell
  glint inside viewfinder corners, installed as scalable SVG and 48–512 px
  hicolor PNGs.
- Shortened `README.md` into a concise landing page and moved detailed command,
  route, and `setup` reference material to `docs/usage.md`.

## Packaging and compatibility

- `aur/shaula` builds from source using the pinned Blood 0.0.22 Linux toolchain
  for both `x86_64` and `aarch64`. Both `aur/shaula` and `aur/shaula-bin` list
  `pipewire-audio` and `libpulse` as optional dependencies for capture sound.
- `[effects]` is written to `config.toml` only when a key differs from its
  default. If you downgrade to the C-based `v0.1.13`, remove `[effects]` from
  `config.toml` first because older versions reject unknown sections.

## Validation

- Checked locally with `./dev check` (all 4 suites: Blood unit tests,
  command compatibility, release contract, and install contract),
  `git diff --check`, `./dev sanitize-check`, local release archive validation
  on `x86_64`, and `./dev install` on Niri.
- Compared against the C implementation in nested Niri across 107 CLI cases,
  overlay protocol output, launcher, Settings, and Preview tools, and verified
  the area and fullscreen capture effects, flash-off mode, Settings controls,
  and pink-lilac borders in isolated Niri sessions.
- Release CI gates publication on native `x86_64` and QEMU-backed `aarch64`
  release builds, archive manifest verification, and AUR `.SRCINFO` checks.
- GNOME and KDE interactive portal and graphical journeys remain unvalidated
  and are not claimed as passing for this release.

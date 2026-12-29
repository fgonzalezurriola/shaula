# Shaula Context

Last updated: 2026-12-29

## Current release

The current release is **v0.2.0**, written in Blood 0.0.22 on `master`
(superseding the final C release `v0.1.13`). It ships the Blood rewrite
(ADR-0007), the post-capture effect with sound and Settings controls, the
pink-lilac selection and hit borders, the scorpion-tail icon, and the
streamlined README. The earlier v0.1.6 image-composition proposal is retained
only as historical design input in `docs/plan-v0.1.6.md`; the bounded
composition and expandable-canvas implementation is part of this release.

The release notes are in `docs/release-v0.2.0.md`. The release procedure and AUR
finalization steps are in `docs/releasing.md`.

ADR-0005 records the bounded expandable-canvas contracts for image composition.
The first slice grows right and down on an opaque canvas, keeps the
base capture non-selectable, shares immutable image assets across history, and
uses bounded persisted recent captures. The vertical file-composition ticket is
implemented on the development branch, including clipboard and recent-capture
sources plus direct bounded canvas controls. Broader QuickShell integration is
deferred because no concrete
non-Noctalia journey currently justifies it. GNOME and KDE release validation
remain pending. The selected first Preview history affordance is action-aware
Undo and Redo text.

The composition sheet accepts up to four sources and supports vertical or
horizontal placement, approved gaps/alignment/sizing, editable image
annotations, one-step undo/redo, and Fit-to-screen. Recent Shaula captures use
`$XDG_CACHE_HOME/shaula/recent-captures`, retaining at most 12 PNGs and 256 MiB.
Direct canvas expansion is right/down only in this slice and uses an opaque
background palette for the added area.

Save configuration now includes a validated default directory and filename
template. `{date}`, `{time}`, and `{datetime}` are the supported template
fields; `.png` and deterministic collision suffixes are added centrally by the
runtime save-destination module. Capture, Preview quick save, Save As
suggestions, notifications, and screenshots-folder actions share that module.
Preview Undo and Redo now expose the next operation in tooltips and accessible
labels while preserving the existing shortcuts and 24-entry history bound.
The CLI also accepts `shaula run` as a compatibility alias for `shaula launch`;
the desktop entry continues to use `launch`.

## Blood rewrite (shipped in `v0.2.0`)

`v0.2.0` replaces all C code on `master` with Blood 0.0.22; tag `v0.1.13` keeps
the final C version. ADR-0007 has the decision, the measurements, and the risks.
`spec/blood-implementation.md` has the packages, build modes, and coding rules.

- Callbacks that GTK reads as `gboolean` return `i32`. Blood's `bool` fills one
  byte and GTK reads four, so a `bool` leaves garbage that only shows in
  optimized builds.
- Run `blood check` before parallel builds on a new `.blood` folder. Meson does
  it through the `check` target. Without it, parallel builds fail with "source
  was superseded by a newer owner".
- Two programs hold everything: `shaula` (CLI, shortcut provider, portal
  helper; no GTK) and `shaula-preview` (Preview, overlay, Settings, launcher).
  The seven installed names are hard links, and each program looks at the name
  it was started with. Copy or package them with the links kept, or the size
  goes from 2.15 MB to 7.6 MB.
- Release builds use `--opt=s`. ADR-0007 has where the size goes.
- Every C source folder was compared with its Blood counterpart, and 17
  differences were fixed.
- Preview keeps the scaled screenshot between frames and draws toolbar icons
  when their group first appears.
- Compared with C in a nested Niri: 107 CLI cases (106 identical, only the
  install path in `setup --dry-run` differs), the overlay and its protocol
  output, launcher, Settings, and Preview tools (all 13 scenes).
- Not run: the CI and release workflows, the AArch64 build, GNOME, KDE, and
  daily use in a real session.

## Capture effect (shipped in `v0.2.0`)

After a capture Shaula plays the attack of the character it shares its name
with, Hell's Snipe of Shaula from Re:Zero, as the anime's season 4 shows it. The
shapes are measured on these frames, so check them before changing one:

- An area gets a firing circle of episode 13 (13:26 to 13:37) beside it. Three
  upright stars run around a seed of light, the circle appears at once, and a
  white needle with a cold halo (episode 2, 19:50) leaves it and ends in the
  middle of the area, which lights up inside a pink-lilac glowing frame matching
  the circle. Everything inside the circle comes in sixes: petals, pale leaves
  in line with them, and chains of loops between.
- A whole screen, or an area that leaves no room beside it, gets what episode 2
  shows from 22:14.8 on. The wheel of the sight is larger than the screen, so
  only its sides show: two pentagons 24.5 degrees apart, a circle and writing.
  Its lens shuts on the middle; then, at 22:17.3, a glint with a slanted and an
  upright beam; and the hit is one quick white flash over everything that was
  captured, on every screen with `all-screens`.
- There is no red point on the target: in the novel (arc 6, chapters 52 and 67)
  the red light is the eye of the scorpion.
- By the owner's choice neither leaves an explosion at the target, and the hits
  are far quicker than in the series.

The drawing and the bundled sounds are made from scratch, the writing is not
that of the series, and no art or audio of it is in the repository, which is
public.

- `src/core/effect.blood` starts and ends it, `src/overlay/strike.blood` draws it,
  and `scripts/make-sounds.py` makes `data/sounds/*.ogg`. The script and the
  drawing share the same times (`NEEDLE` and `BURST`), so change both together.
- One process, `shaula-overlay --strike`, owns the picture and the sound player.
  It starts the player before GTK, because each needs 50 to 100 ms to begin:
  measured on a silent PipeWire server, sound and picture start within 35 ms of
  each other. It lives until both are over, and `effect.lock` holds both ids.
- Preview opens about 95 ms after the needle lands (measured with a GPU), so the
  light of an area has to be nearly gone by then.
- The overlay paints on the CPU, so a frame costs what its area does: at most
  17 ms for a whole 1080p screen and about 5 for an area. The circle, the stars, the
  lens and the light are drawn once and then only turned, stretched and faded.
  Cairo is slow at stretching and fading at once, so `Stamp.press` does one after
  the other, and very slow at shrinking a picture with its own choice of filter.
  The wheel of the sight is cheaper to draw in every frame than to turn as a
  picture. The flash is a plain GTK colour, not a piece.
- `sounds/snipe.ogg` and `sounds/burst.ogg` next to the configuration replace the
  bundled ones. Clips cut from the series belong there and never in `data/`.
- It must never reach an image: it starts after the pixels are taken, and the
  next capture ends one that is still playing, sound included
  (`shaula.stop_effect`).
- `[effects]` controls it, and so does "Capture effect" in Settings, where "Try
  it" plays the form as it is: `visual`, `flash`, `sound`, `volume`, and `area` and
  `fullscreen` for the captures that get it. Without `flash` an area only lights
  its edge, and the glint of a whole screen dies out slowly instead. The volume is
  50 by default, by the owner's choice, and 100 plays the clip as it is.
  `--headless` captures and the contract scripts never play it.
- The C version and older builds refuse a configuration with `[effects]`, so that
  section is written only once one of its keys differs from the default.

## CLI and agent contract

`src/cli/main.blood` owns the plain-text meta commands: `--help`/`-h`/
`help`, `--version`/`-V`/`version`, and `--skills`/`skills`. Extra arguments
return `ERR_CLI_USAGE`. `VERSION` in `src/core/json.blood`
must match the Meson project version, and the release contract checks it. `--skills` prints an installable `SKILL.md`; update it
and the help text whenever capture flags change. `shaula settings --json` links
to both and advertises captures with `--headless`, except `capture_area`, which
opens a picker and lists the four `--no-*` flags.

- `--headless` is the agent and script flag. It disables Preview, copy, save, and
  notifications regardless of config or flag order, and skips history and the
  recent-captures cache without a warning or `partial`. Explicit `--copy` and
  `--save` still apply. `--preview`, or area and quick without `--geometry` or
  `--dry-run`, returns `ERR_CLI_USAGE` before the session lock. The portal
  backend returns `ERR_CAPTURE_MODE_UNSUPPORTED` because it can prompt.
- `--no-copy`, `--no-save`, and `--no-notify` override the configured
  after-capture behavior. Those captures still enter local history and the
  recent-captures cache.
- `--output` is made absolute before capture, so JSON and history never hold a
  relative path. Paths containing `|` or a newline skip history with the
  `history_unavailable` warning.
- A failed capture shows a "Could not capture screenshot" notification when
  `notifications.errors` is on, because shortcut captures have no visible
  stdout. Cancelled, already-running, usage, `--dry-run`, and `--no-notify` runs
  stay silent. Copy-only captures without Preview show the copied notification.
- `--output-name <name>` (fullscreen, focused) passes the output to `grim -o`
  without resolving focus. An unknown output returns
  `ERR_CAPTURE_BACKEND_UNAVAILABLE`.
- `--geometry "X,Y WxH"` (area, quick) uses global logical coordinates, never
  launches the overlay or frozen source, and does not replace `previous-area`.
- Without `--output-name`, fullscreen and focused captures use the only output, or
  probe focus through Niri, Sway, or Hyprland IPC, or map an invisible 1x1 layer
  surface and read where the compositor placed it. When no focused output can be
  resolved they capture every output and add the `focused_output_unavailable`
  warning.
- `capture window` always returns `ERR_CAPTURE_MODE_UNSUPPORTED`, with or without
  `--window-id`, and is not listed in `--help`.
- Misused or malformed targeting flags return `ERR_CLI_USAGE`. On the portal
  backend both return `ERR_CAPTURE_MODE_UNSUPPORTED` with the flag in details.
- `latency_ms` is the measured time for backend capture plus PNG validation.
- `--dry-run` only affects area, quick, and previous-area; fullscreen and
  all-screens still capture.

`floating_relative_to` is validated on CLI save, load, and persistence. Preflight
takes `retryable` from the error taxonomy and escapes the compositor label. The
recent-captures cache ignores symlinks and orders by nanosecond mtime. Config
saves keep the newest 5 regular `config.toml.shaula-backup-*` files.

Focused-output probes and Preview results are parsed with Blood's `std.json`.
Settings reads the configuration in its own process instead of running
`shaula config show`.

The agent CLI change passed `./dev check` and `./dev strict-check` (36 tests each, before
the suite was trimmed),
`git diff --check`, and live Niri captures with `--geometry` and `--output-name`
that left `previous-area` and the screenshots folder unchanged. Portal behavior
was checked only through a forced backend, not on GNOME or KDE. The Hyprland and
no-focus fallback routes were checked with stub `hyprctl` and `grim` binaries,
not on those compositors. The next section replaces that gap.

## Wayland compatibility

`src/core/wayland.blood` reads the compositor's protocol list and
outputs, and ADR-0003 describes how that selects the capture route. v0.1.11 and
older routed by desktop name and returned `ERR_UNSUPPORTED_COMPOSITOR` on
`ubuntu:GNOME`, COSMIC, Cinnamon, Pantheon, Budgie, XFCE, and LXQt. `explore` now
lists outputs on every compositor; off Niri it has no windows or workspaces and
warns with `explore_windows_unavailable`.

Checked on 2026-12-08 with real compositors in an isolated Arch root, all
headless or nested, most with two outputs:

| Session | Route | Result |
| --- | --- | --- |
| Sway 1.12, labwc 0.20, Wayfire 0.11 | grim | Fullscreen, all-screens, active output; frozen overlay on Sway and labwc |
| Hyprland 0.57 | grim | Fullscreen, all-screens, active output |
| COSMIC 1.12 (one output) | grim, ext protocol | Fullscreen, all-screens, clipboard |
| river 0.5 without a window manager | grim | Captures every output; active output unknown |
| KDE KWin 6.8 | portal | Fullscreen cropped to the active output, all-screens, clipboard |
| GNOME Shell 51 as `ubuntu:GNOME` | portal | Fullscreen, all-screens, area, clipboard, shortcut approval and activation |
| Weston 15 | none | `ERR_CAPTURE_BACKEND_UNAVAILABLE`, as expected |

Not checked: KDE area picker and shortcut approval (the request reaches
`xdg-desktop-portal-kde`, but its dialog did not render without Plasma),
GNOME shortcut persistence after a new login, and any of these on physical
hardware. The screenshot permission was granted in the portal's permission store
instead of through its dialog.

Shells started outside the desktop session have no `WAYLAND_DISPLAY`: an agent
host or terminal multiplexer launched before login, ssh, systemd services. On
2026-12-10 the T3 Code terminal and its agents failed with
`ERR_UNSUPPORTED_COMPOSITOR`, because T3 Code started 18 s before niri.
`src/core/session.blood` runs first in `main()` and fills the variables:

- it takes `WAYLAND_DISPLAY` from `systemctl --user show-environment`, which
  niri-session, GNOME, KDE and uwsm fill, together with `NIRI_SOCKET` and
  `XDG_CURRENT_DESKTOP`/`XDG_SESSION_DESKTOP` when they are unset;
- otherwise it uses the user's only live `wayland-*` socket in
  `XDG_RUNTIME_DIR` (falling back to `/run/user/<uid>`), plus the matching
  `niri.<display>.<pid>.sock`;
- a socket counts only when this user owns it and it accepts a connection, so
  stale sockets of crashed or nested compositors are skipped; with several live
  sockets it does not guess;
- an empty `WAYLAND_DISPLAY` or any `SHAULA_COMPOSITOR` disables it, which keeps
  the QA override tests deterministic.

`doctor --json` reports `.wayland.source` as `inherited`, `systemd` or
`runtime_dir`. Checked from the T3 Code shell: both paths found `wayland-1`
and skipped a stale `wayland-2`, and a headless fullscreen capture succeeded.
The installer validates with the release binary, so `install.sh` from such a
shell keeps failing until a release ships this.

The overlay defines fallback accent colors, because plain GTK themes lack them
and the Capture label was unreadable. `shaula setup` restores the Noctalia bar
widget, with its position and options, from the newest settings backup.

## Noctalia 5

ADR-0006 records how setup integrates with Noctalia 5 (`src/core/noctalia.blood`,
plugin in `integrations/noctalia-v5/shaula/`). Through v0.1.12, setup and
`./dev` only knew Noctalia 4. On Noctalia 5 setup reported the integration as
installed while Noctalia ignored the files it wrote, and `./dev dev-install`
started Noctalia 4 next to the running Noctalia 5. The plugin started as a
hand-made port in `~/.local/share/noctalia/plugins/shaula`; setup now moves
such a copy to `~/.local/state/shaula/backups/`.

Checked on 2026-12-10 with Noctalia 5.6.0, first in a nested niri with isolated
XDG directories, then on the real session:

- Install, a repeat install (unchanged), removal, a repeat removal, and
  reinstallation to the saved bar position.
- An existing `[widget.<name>]` alias counts as present, so the widget is not
  added twice.
- A stopped Noctalia is skipped.
- `~/.config/noctalia/config.toml` stays unchanged.

The menu panel was not opened in the nested session, because `noctalia msg
plugin` needs an `onIpc` callback. Its Luau is unchanged from the hand-made port.

## Capture latency and overlay targeting

The live and frozen area selectors share the firing circle's white line and
pink halo. The glow stays outside the crop except for one pixel of white at
the edge. It is static selection feedback, independent of the post-capture
animation settings. Fullscreen captures skip the selector.

The frozen overlay background is an uncompressed PNG (`grim -l 0`, grim 1.4+),
and crops and Preview exports use a fast compression level. On the 1080p
development output the C version measured that this cut the background from 249 to 26 ms and a
1900x1000 crop from 666 to 79 ms. File size depends on content: that crop was 5%
smaller, and an annotated UI export was 27% larger than Cairo's. Killed captures
can leave a background behind; the next frozen capture removes it under the
session lock.

Live and frozen overlays both receive the focused output name. Without one, the
overlay uses the only monitor, or the monitor its surface mapped to. Live mode
previously assumed a 1920x1080 output at `0,0`, so it failed on any other layout.
Old and new binaries were compared in a nested Niri with its output at `1920,0`.
Frozen capture needs the active output. Compositors that cannot report one also
cannot map the overlay, so the background never shows several outputs.

## Preview launch contract

`Config.preview_vars` sets every config-driven
`shaula-preview` variable for both `capture` and `preview`. The Zig port had
dropped the notification toggles, the window size for captures, and
copy-on-accept. Captures with copy enabled now copy immediately and again on
Enter, so the clipboard ends with the edited image. A configured
`save_to_folder` is ignored while Preview opens; an explicit `--save` is not.

Preview tracks `path_has_edits`, so Copy after save and undo exports the visible
image instead of the saved annotated file. On startup it deletes PNGs older than
24 hours from the runtime captures directory, and only `shaula-preview-*.png`
from the shared temporary directory.

Shortcuts, the launcher, and the desktop entry no longer pass `--save`, so
`config.toml` decides whether fullscreen and all-screens captures are saved. A
Niri keybinding block installed earlier keeps `--save` until shortcuts are
applied again.

## Capture session lock

`capture.lock` is held with `flock()` until just before Preview. The kernel
releases it when the process dies, so stale locks cannot exist. The empty file
stays in place by design. v0.1.10 and older read that file as a malformed PID
lock and return `ERR_CAPTURE_IN_PROGRESS` until it is deleted or the session
ends, so do not mix old and new binaries in one session.

## Runtime architecture

Shaula's capture, Preview, Settings, and CLI commands remain short-lived. ADR-0004
introduces one narrowly scoped optional resident process,
`shaula-shortcut-provider`, only to own an approved GlobalShortcuts portal
session and dispatch activations to the existing capture commands.

Capture routing follows ADR-0003:

- Sessions that offer output capture and layer-shell use the native `grim` route.
- Other supported Wayland sessions use the Screenshot portal route.
- Missing or unavailable routes return deterministic errors.
- The release and installer payload includes the CLI, overlay, Preview,
  Settings, launcher, shortcut provider, portal screenshot helper, desktop
  entry, icons, Noctalia integration, and release manifest.

Every program looks for the others next to itself first, so the `./dev` live
commands exercise the current checkout and not an older installation.

`spec/architecture.md` lists the packages and what each module owns, and
`spec/blood-implementation.md` has the rules for writing them. In short:
`src/core` is the library without windows or foreign code, `src/cli` is
`shaula` with the shortcut provider and the portal helper, `src/tools` is for QA
only, `src/ui` is the only binding to GTK, and `src/overlay`, `src/windows`, and
`src/preview` are the windows, built together as `shaula-preview`.

The generic shortcut module is shared by Settings, `shaula setup`, and explicit
`shaula shortcuts` commands. It prefers a verified XDG GlobalShortcuts portal
session and preserves desktop approval, remapping, and rejection. If the portal
is not viable and a Niri config exists, Shaula checks for conflicts, creates a
full backup, and installs only a marked managed keybinding block. Unsupported
shortcut setup remains non-fatal because the universal menu and desktop launcher
actions invoke capture commands directly.

Settings now edits four Shaula-owned preferred bindings. The normalized,
uniqueness-checked preferences are stored separately in
`$XDG_CONFIG_HOME/shaula/shortcuts.ini`; portal-approved mappings remain
provider-owned status and continue to be authoritative. Applying preferences
asks the live portal provider to rebind its session. On Niri, Shaula preflights
conflicts before persistence, rewrites the managed block, validates and reloads
the live config when possible, and preserves an advisory manual reload path when
IPC is unavailable. Defaults remain `Ctrl+Shift+1–4`.

Shortcut choice state remains separate from installed shortcut state, but it no
longer blocks application launch. `shaula launch` always opens the compact GTK
launcher with the four capture modes, Settings, the screenshots folder, and
problem reporting. Settings presents global shortcuts as an optional first
section and keeps the launcher available as the universal fallback. Shortcut
labels appear only while the shortcut backend reports them active.
The terminal aliases `shaula` and `shaula menu` route to the same stable
`shaula launch` command used by the desktop entry.
The portal provider uses a user-owned XDG autostart entry created only after
explicit enablement and removed on disable or uninstall.

The universal launcher disables GTK animations for its process and unmaps its
window before dispatching an action. Capture dispatch waits 150 ms, exceeding
the current Niri 100 ms close animation, so a composited closing menu cannot be
included in capture output.

## Clipboard publication and replacement

Clipboard publication uses `wl-copy` through the central process-execution
module. `wl-copy` owns the Wayland selection through data-control, avoiding the
input-event serial that prevents a standalone GTK/GDK CLI helper from reliably
claiming the clipboard on Niri and other wlroots compositors.

Preview `Ctrl+C` and the toolbar Copy action always publish the current
composited image, including annotations even when an annotation is selected.
When annotations are selected, `Ctrl+C` also preserves them in the
preview-local clipboard for `Ctrl+V`; `Ctrl+X` continues to provide editable
annotation cut/paste.

Preview exports commit any active text draft before choosing the original PNG
or rendering the document. This includes re-edits, new text, and empty-text
deletion, using the normal undo and selection behavior. Ctrl+C, Ctrl+S, and
Ctrl+Shift+S remain image export actions while the text editor is active;
Ctrl+C also refreshes the preview-local annotation clipboard after committing.
A temporary GTK reproduction confirmed stale copy/save PNGs during a text
re-edit before the fix; committed selection alone exported correctly.
The dev launcher no longer forces the legacy GTK clipboard provider override:
that private test seam bypasses `wl-copy` and can report readiness without
replacing the system clipboard on Niri. Normal dev runs use the production
`wl-copy` publication route; explicit provider overrides remain available.
Validation for this fix passed all 36 `./dev check` checks, `git diff --check`,
and `./dev dev-install --yes` from the imported graphical session. The temporary
GTK/Xvfb reproduction passed copy/save pixel comparisons, repeated Ctrl+C
re-edits, empty/new drafts, the first edit on an unchanged PNG, and undo/redo.
A real `./dev run clipboard copy-image` followed by `wl-paste --type image/png`
returned identical PNG bytes after removing the dev override; before removal,
publication reported success while the clipboard retained unrelated MIME types.
The temporary reproduction was removed without adding regression tests.
Interactive editor and Save As dialog validation remain pending.

`clipboard import-image` reads the current Wayland clipboard with
`wl-paste --no-newline --type image/png` (`SHAULA_WL_PASTE_BIN` overrides it).
Disabled clipboard or a `wl-paste` that cannot start returns
`ERR_CLIPBOARD_UNAVAILABLE`; no image, non-PNG bytes, more than 128 MiB, or an
unwritable destination returns `ERR_CLIPBOARD_IMPORT_INVALID`. Without
`--output` the PNG goes to the runtime capture directory as
`imported-<datetime>.png`. The Noctalia adapter's `open-clipboard-image` action
uses this command; there is no clipboard state file.

The GTK `shaula-clipboard-provider` binary and its D-Bus handoff are removed.
`install.sh --uninstall` still deletes the binary left by releases up to
v0.1.10. `SHAULA_CLIPBOARD_PROVIDER_BIN` remains only as a test seam.

Deterministic outcomes of that test seam are:

- provider exit code 35: clipboard unavailable;
- provider spawn failure: clipboard unavailable;
- malformed readiness: protocol invalid;
- readiness timeout: timeout;
- other provider exit: provider failed;
- text-copy failures: text-specific user-facing messages;
- readiness protocol stays off caller stdout and diagnostics remain on stderr.

`assert-command-compatibility.sh` is the only remaining user of this seam.

## Capture history

`src/core/store.blood` owns the history location:
`SHAULA_HISTORY_FILE` when set, otherwise
`$XDG_STATE_HOME/shaula/history/latest.v1` (default `~/.local/state`). Writers
create missing parents with mode 0700. Entries carry a 1-based string `id` with
`"1"` the newest, so ids shift after each capture. `history show --id` accepts
`latest` or such an id; anything else returns `ERR_HISTORY_ENTRY_NOT_FOUND`.
History survives reboots, but unsaved captures in the runtime directory do not,
so an entry's `path` can be missing.

## Release artifacts and installer

Release CI builds, tests, stages, validates, checksums, and publishes:

- `shaula-linux-x86_64.tar.gz`
- `shaula-linux-aarch64.tar.gz`

AArch64 uses a QEMU-backed native `linux/arm64` Ubuntu build. The archive
validator checks every installed executable with `readelf`, verifies executable
modes, requires the exact manifest-backed payload, rejects symlinks and unlisted
files, and confirms that `share/icons/hicolor/index.theme` is absent.

The installer maps `x86_64` and `amd64` to the x86_64 archive, and `aarch64` and
`arm64` to the AArch64 archive. Installer contract tests exercise all four
machine strings, checksum verification, payload installation, and the missing
payload failure path.

On 2026-08-13 the optimized current-checkout x86_64 archive and installer
contract were revalidated locally. The archive is 443956 bytes with SHA-256
`ed2f3ed333a744537da871a812c6d454514d150082ed717fb9a74d1cfb3a4b36`.
AArch64 remains pending because this environment has no configured cross file,
AArch64 sysroot/compiler, QEMU user emulator, or running Docker daemon; the
existing AArch64 artifact validates as an archive but is not current-checkout
evidence.

Release CI rejects a tag unless it is exactly `v` plus the Meson project version
and `docs/release-<tag>.md` exists with the matching heading.

## AUR state

Tag release CI publishes both `aur/shaula` and `aur/shaula-bin` to the AUR as
`<version>-1`, with final immutable checksums and regenerated `.SRCINFO` files in
the temporary AUR clones.

- `shaula` builds the release tag from source on x86_64 and AArch64. It
  downloads the pinned Blood toolchain, because no distribution packages it.
- `shaula-bin` selects the matching x86_64 or AArch64 release archive and
  installs the complete manifest-backed payload.
- `wl-clipboard` is a required runtime dependency for both packages.
- AUR publication uses the dedicated unencrypted deploy key
  `~/.ssh/id_aur` (comment `shaula-aur-deploy`), registered in the AUR
  account. It is independent from the personal `id_ed25519` key.

Manual AUR publish is replaced by the release pipeline (see
`docs/releasing.md`). Checked-in PKGBUILDs intentionally retain `SKIP`; the
workflow replaces those markers only in writable AUR clones before pushing.

## Developer workflow

- The canonical short project description is
  `Capture, annotate, save, and copy screenshots on Wayland`. It is used for
  desktop metadata, package descriptions, the README opening, and the product
  landing page; the GitHub repository description matches it.
- `README.md` is a short landing page: what Shaula is, the demo, installation,
  shortcuts, and a first command. Operational detail (capture routes, `setup`
  flags, headless errors, Noctalia) goes in `docs/usage.md`. The release contract
  greps the README for `latest stable release is **vX.Y.Z**`.
- Issues and PRDs are tracked as scratch files under `.scratch/<feature>/`
  following `docs/agents/issue-tracker.md`; there are no GitHub issues. The
  active roadmap backlog is migrated into `release-validation`,
  `image-composition`, `save-and-history`, and `quickshell-integration` ticket
  packages under `.scratch/`.
- The Astro landing page is deployed at
  `https://shaula-screenshotter.pages.dev/`. `scripts/deploy-web.sh` rebuilds
  `web/dist` and performs the manual Wrangler deployment; no Worker or automatic
  workflow is required for this static site.
- The Astro landing page now uses a flat, editorial visual system without the
  previous glow, grid, or gradient treatment. Its v0.1.9 content describes the
  universal launcher, automatic grim/portal routing, default recommended
  shortcuts, current annotation workflow, and both portable and AUR installation
  paths. The hero install card uses Linux and AUR tabs. AUR shows both package
  install and `shaula setup` as explicit command lines; each tab has one
  icon-only copy control inside the command panel. A compact note below the
  commands lists `Ctrl+Shift+1–4`, their four capture actions, and the possible
  desktop approval step.
- The landing page now reserves its compact product descriptor for the hero,
  removes non-semantic feature numbering, and uses a full-width post-install
  row instead of a colored side stripe. Orange remains concentrated in product
  status and primary actions so the visual identity survives the quieter pass.
- Landing-page text color now uses explicit ink, muted, and quiet roles instead
  of white-alpha utilities. The quiet metadata token is brand-tinted and clears
  WCAG AA at 5.33:1 against the base surface; orange is reserved for primary
  actions and meaningful automatic/stable states.
- The landing-page polish pass adds balanced heading and prose wrapping,
  complete pressed/reduced-motion states, and 44px copy controls. Copy success
  is announced through a live region; when clipboard access fails, the command
  is selected for manual copying. The unused duplicate product-media component
  was removed to prevent content drift.
- The landing-page demo is delivered as a muted, autoplaying, looping HTML video
  instead of an animated GIF. The primary VP9 WebM and H.264 MP4 fallback are
  1280x720 at 30 fps, with a WebP poster and no audio. The current 27.63-second
  edit removes the first 25 seconds from the previously optimized cut.
- The landing page is now intentionally limited to four beats: a plain Wayland
  screenshot-tool hero, portable/AUR install commands, the product demo, and a
  GitHub/star call to action. The open-source section includes one concise stack
  paragraph covering C11, GTK4, GLib/GIO, Cairo/Pango, gtk4-layer-shell, and
  Meson. Its GitHub action is vertically centered against the complete text
  block and includes the GitHub mark for faster recognition. The feature inventory, capture-routing table, implementation stats,
  trust-label list, release-note CTA, and repeated marketing explanations were
  removed as redundant complexity.
- The install selector now sits in the hero's right column on desktop and stacks
  below the headline on narrow screens. Its Linux/AUR switch is a compact
  segmented control; commands wrap without horizontal scrolling, and the copy
  action is a small corner control rather than a full-height column. The desktop
  column is widened enough for the portable command to settle into two lines.
  The mobile header hides secondary anchor links before they crowd the brand, while the
  GitHub action keeps a visible star icon and an accessible label at every width.
- Landing-page typography now mirrors Shaula's two annotation text modes: Geist
  is the primary interface and command face, while Excalifont is reserved for
  selective handwritten accents. Both webfont sources are version-pinned and
  retain local-font fallbacks for installed development environments.
- The navbar and browser favicon both import the canonical application mark from
  `src/preview/icons/hicolor/scalable/apps/shaula.svg`; the landing page no longer
  substitutes a lettermark or simplified favicon for the Shaula brand asset.
  The mark is a scorpion tail, for the star at the stinger of Scorpius that
  gives Shaula its name, around the glint of a spell, inside the corners of a
  viewfinder. The owner chose it on 2026-12-28 among five proposals made with
  Gemini; it is redrawn as vectors and copies no art of the series. It brings its
  own dark tile, because the white glint and corners vanish on light surfaces.
  `favicon.svg` and the two favicons in `web/public` are copies of it. Astro emits the imported favicon with a content hash, preventing old
  cached lettermark assets from surviving icon changes. Meson uses
  `rsvg-convert` to generate the installed 48, 64, 128, 256, and 512 pixel
  desktop assets from the same source. The browser title remains `Shaula`.
- `./dev` now imports the active graphical session without forcing Niri or a
  hard-coded Wayland display, so runtime compositor detection is exercised.
- Preview toolbar and properties icons preserve their stroke-based SVG shapes
  while resolving `currentColor` from each mapped widget's computed GTK
  foreground. This supports custom light/dark CSS and suggested-action colors
  without guessing theme polarity or invoking GTK's fill-based traditional
  symbolic renderer.
- Build-tree runs resolve the shortcut provider and graphical helpers from the
  current checkout instead of accidentally mixing in an older local install.
- `./dev menu` opens the universal launcher and `./dev shortcuts` reports the
  current portal status; an explicit shortcut action can be appended.
- `./dev doctor` reports Niri state as optional because the universal Wayland
  workflow does not require Niri.
- Interactive `shaula setup` now presents the recommended capture shortcuts as
  `[Y/n]`: pressing Enter enables `Ctrl+Shift+1–4`, while `n` and
  `--no-shortcuts` preserve a clear opt-out. Niri and Noctalia integration
  questions remain opt-in `[y/N]` prompts.
- `./dev install` is the canonical complete local development install. It builds
  the checkout, installs all application payload and integrations, accepts the
  installer prompt automatically, enables the recommended `Ctrl+Shift+1–4`
  shortcuts by default, and reloads Noctalia 4 when it is running (Noctalia 5
  picks up the plugin live). `--no-shortcuts` is
  the explicit opt-out; the removed `--niri-keybinds` alias is not supported.
  Re-enabling shortcuts also repairs managed Niri blocks that reference an old
  executable location.
- `./dev uninstall` removes the files and optional integrations installed by
  `./dev install` or `./dev dev-install`, while preserving the Shaula config file.
- Settings exposes **Configure Shortcuts** whenever the portal provider is
  running. The desktop portal remains responsible for selecting and approving
  the bindings for Quick, Area, Fullscreen, and All Screens.
- Shortcut actions hide their `GtkFlowBoxChild` containers as a unit, preventing
  empty cells. Unsupported state exposes **Try Again** and suppresses the
  redundant status-only **Check Again** action.
- Both public installation routes detect required runtime support. AUR delegates
  declared dependency installation to pacman and its hooks emit red warnings for
  missing capture infrastructure; the portable installer checks requirements
  before writing user files and renders fatal diagnostics in red on a terminal.

## Test suite

`./dev check` runs 4 Meson tests: `blood` (24 unit tests, written next to the
code) and the 3 `contract` tests in `scripts/qa/`. The capture scripts use
private XDG directories. `.github/workflows/build.yml` runs `blood` and
`command-compatibility`, and the unit tests again under ASan and UBSan.
`scripts/qa/` keeps only scripts run by Meson, release CI, or `./dev qa`; its
README lists them. The 36-test counts below belong to the C version.

## Verified release state (C version)

The v0.1.9 composition, save, shortcut, setup, installer, and documentation
changes have passed strict Werror and ASan/UBSan builds with all 36 tests in
each build. The
installer and release contracts pass, `./dev install` completes on the current
CachyOS/Niri session, and locally regenerated `makepkg --printsrcinfo` output
matches both checked-in AUR `.SRCINFO` files. A container repetition of the AUR
metadata check was unavailable because the installed Docker client has no active
daemon; local makepkg validation covered the same generated metadata comparison.

The current source state has passed:

- normal x86_64 build and all 36 Meson tests;
- focused shortcut backend, provider lifecycle, launch routing, Settings mapping, and
  desktop-entry action tests;
- strict x86_64 Werror build and all 36 Meson tests;
- x86_64 ASan/UBSan build and all 36 Meson tests;
- the release, installer, manifest, desktop-entry, and AUR metadata contract
  tests;
- optimized x86_64 archive validation passed for the current checkout;
- the tag workflow must pass its QEMU-backed native AArch64 Werror build and
  archive validation before publishing the release;
- local development install through `./dev install`;
- `git diff --check`;
- focused clipboard lifecycle and replacement tests;
- installer architecture-selection and AUR metadata consistency checks.
- CI regenerates AUR `.SRCINFO` files from writable temporary package copies;
  the repository remains mounted read-only inside the Arch validation container.
- Build and release containers install the required `wl-clipboard` runtime, and
  both workflows use the same writable-copy AUR metadata validation.
- GitHub workflows use Node.js 24-based v5 checkout and artifact actions.
- Release AUR publication requires the `AUR_SSH_KEY` repository secret and now
  fails before SSH setup with an explicit GitHub Actions error when it is absent.
- The release workflow hardens publication: a tag-scoped `concurrency` group
  prevents two pipelines from publishing the same tag in parallel, every job
  has bounded `timeout-minutes`, and `publish-release` runs in the `release`
  GitHub environment so repository admins can attach required reviewers and
  environment-scoped secrets. The optional `AUR_AUR_FINGERPRINT` secret pins
  the `aur.archlinux.org` Ed25519 hostkey so a silent hostkey rotation or
  MitM fails closed at AUR push time.

Live Niri validation:

- A real portal enable attempt returned `unsupported`; `./dev install` then
  selected the Niri fallback and reported `enabled: capture shortcuts (niri)`.
- Before editing, Shaula created
  `config.kdl.shaula-backup-1784515129`; its SHA-256 exactly matches the
  pre-install config hash. The resulting config contains one balanced managed
  keybinding block and preserves all user-owned content.
- Public shortcut status reports backend `niri`, state `active`, activation
  ready, and the four `Ctrl+Shift+1` through `4` triggers. No portal-provider
  autostart entry remains.
- `niri validate` accepted the updated config, and `niri msg action
  load-config-file` reloaded it successfully.
- At 20:01:21, more than 15 minutes after that capture completed, the NVIDIA
  driver began reporting Xids 56 and 11 against Niri. The sequence progressed
  through a GSP timeout to Xid 79 (`GPU has fallen off the bus`) at 20:03:23.
  The NVIDIA-owned HDMI output froze while the AMD-owned laptop panel and Niri
  IPC remained responsive; `nvidia-smi` could no longer obtain a device handle.
  Two later Shaula scopes started only after the initial Xids, and neither
  produced a capture file. The same Smithay `glTexSubImage2D` bounds error had
  also occurred twice earlier in the session. The evidence is preserved without
  assigning causation in
  `diagnostics/niri-nvidia-freeze-2026-07-19T2001-0400/`.
- The user session also had an unrelated FortiClient tray crash loop every three
  seconds, adding load and journal noise during validation.
- Repeated `shaula setup --shortcuts --no-integrations` left the Niri config hash
  unchanged.
- `shaula setup` now reloads the live Niri config after writing managed
  keybindings or the Preview rule. The reload path validates the target config
  first, treats IPC failures as advisory, and prints the manual
  `niri validate && niri msg action load-config-file` recovery command when the
  compositor cannot be reloaded automatically.
- `shaula launch` opened the universal GTK capture menu independently from the
  persisted shortcut choice.
- `./dev all` completed a real 1920x1080 `grim-wlroots` all-screens capture with
  clipboard publication, no partial result, no warnings, and no stderr
  diagnostics.
- `./dev capture` launched the real area overlay. This non-interactive execution
  channel could not draw a region, so the test-owned overlay was cancelled;
  process termination and capture-lock cleanup were verified.

GNOME and KDE interactive portal/graphical validation on real desktops is **not
checked for the current implementation**; see Wayland compatibility for what a
headless session covered. v0.2.0 ships without claiming those journeys passed.

## Release boundary

The `v0.2.0` release commit and tag publish the completed work described above.
The release workflow gates publication on optimized x86_64 and QEMU-backed
AArch64 archives. GNOME and KDE portal journeys remain unvalidated, and v0.2.0
does not claim that they passed.

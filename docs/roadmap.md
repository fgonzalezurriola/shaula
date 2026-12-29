# Shaula Roadmap

Shaula captures, annotates, saves, and copies screenshots on Wayland with a
native capture overlay and post-capture Preview/editor.

## Released: v0.1.5

v0.1.5 was released on 2026-06-24 after manual validation of the primary
Wayland/Niri journeys. Detailed historical notes live in
`docs/release-v0.1.5.md`.

## Released: v0.1.6

v0.1.6 completes the Meson/C production port and the universal Wayland release
contracts described by ADR-0002 and ADR-0003.

The release bar includes:

- deterministic native `grim` versus Screenshot portal selection;
- a bundled clipboard provider with bounded readiness, complete child cleanup,
  detached successful lifetime, and race-free provider replacement;
- manifest-backed x86_64 and AArch64 release archives;
- installer architecture selection and complete payload validation;
- source and binary AUR metadata prepared for both architectures;
- exact tag/version and release-note gates in release CI;
- no known failing unit, contract, strict, sanitizer, install, archive, or package
  metadata check;
- live Niri capture validation where the current environment permits it.

GNOME and KDE interactive portal/graphical validation was not checked for v0.1.6
and was deferred. The v0.1.6 release does not claim that
those graphical checks passed.

Detailed notes and release procedure:

- `docs/release-v0.1.6.md`
- `docs/releasing.md`
- `docs/adr/0003-universal-wayland-runtime.md`
- `docs/adr/0004-global-shortcuts-provider.md`

## Shipped foundation

- Native Wayland capture overlay and GTK Preview/editor.
- Quick, Area, Fullscreen, All Screens, Window, and Previous Area capture paths.
- Direct CLI orchestration with short-lived capture helpers and one optional,
  narrowly scoped resident provider for approved portal shortcuts.
- Niri/wlroots `grim` capture and generic Screenshot portal capture routes.
- Noctalia Bar Widget with packaged installer integration.
- Copy, Save, Save As, Done, Discard, and actionable save notifications.
- Undo/redo history for document edits.
- Multi-annotation selection, clipboard, duplicate, move, and delete.
- Explicit system-clipboard paste for text and image annotations.
- Rectangle, Arrow, Line, Text, Pen, Highlight, Measure, Spotlight, Crop,
  Blur, pixel Erase, and Annotation Eraser workflows.
- Passive color sampler with Tab copy and swatch-to-active-color apply.
- Native Settings UI, setup wizard, release installer, and AUR packaging.

## After v0.1.6

The image-composition and expandable-canvas work was intentionally not part of
the v0.1.6 release. Its design material remains in:

- `docs/plan-image-composition.md`
- `docs/preview-expandable-canvas-design.md`
- `docs/plan-v0.1.6.md` as the original, superseded release-number proposal.

## Released: v0.1.7

Consolidated pending work, driven by real usage:

Release-hardening completed in the current checkout:

- Settings exposes portal-owned configuration for all four capture shortcuts.
- The universal menu remains available when GlobalShortcuts is unsupported.
- `./dev install` is the complete local development installation command.
- Portal-unavailable Niri installs create a full config backup and add one
  conflict-checked, marked, symmetrically removable shortcut block.
- Portable and AUR installation paths detect required runtime infrastructure;
  important failures are prominent and actionable.
- Active development and release documentation uses the current install flow.

Release validation completed for the current checkout:

- Strict Werror and ASan/UBSan builds pass all 36 tests.
- Installer and release contracts pass.
- `./dev install` completes with capture-route, Preview, clipboard, Niri rule,
  and Noctalia validation on the current CachyOS/Niri session.
- Both AUR `.SRCINFO` files match locally regenerated `makepkg` metadata and
  both package hooks pass Bash syntax validation.

## Released: v0.1.8

v0.1.8 is a focused patch on top of v0.1.7. `shaula setup` now validates and
reloads the live Niri config after writing or removing managed Niri keybindings
or the Preview rule. When IPC reload is unavailable, setup prints the manual
reload command without failing the already-written configuration.

## Released: v0.1.9

Released with:

- Settings edits and persists four normalized, unique preferred capture
  shortcuts.
- The live portal provider reloads preferences and rebinds its session while
  preserving desktop-approved mappings as authoritative status.
- Niri conflict detection, managed-block rendering, and live reload use the
  configured bindings.

Release validation status at tagging:

- optimized x86_64 archive and installer validation are resolved;
- the release workflow gates publication on its QEMU-backed AArch64 build;
- GNOME and KDE portal journeys remain unvalidated and are not claimed as
  passing for this release.

The bounded image-composition and save/history ticket packages are included.
QuickShell remains explicitly deferred because no
concrete non-Noctalia journey currently justifies it.

## Released: v0.1.11

Released with a scriptable CLI for agents (`--skills`, `--headless`), faster
frozen capture and cropping, and Preview, overlay, and notification fixes. See
`docs/release-v0.1.11.md`. GNOME and KDE portal journeys remain unvalidated.

## Released: v0.1.12

Released so Shaula starts on any Wayland desktop with a capture route, choosing
between `grim` and the Screenshot portal from the compositor's protocols. See
`docs/release-v0.1.12.md`. Full GNOME and KDE desktop journeys remain
unvalidated.

## Released: v0.1.13

Released with Noctalia 5 bar integration through a plugin source (ADR-0006),
and with Wayland session discovery for shells started outside the desktop
session, such as agent hosts. See `docs/release-v0.1.13.md`.

## Released: v0.2.0

Rewrote Shaula from C into Blood 0.0.22 (ADR-0007), added the Re:Zero-inspired
post-capture effect with bundled sounds, Settings controls, and pink-lilac
selection/hit borders, replaced the application icon with the scorpion-tail
mark, and streamlined the README. See `docs/release-v0.2.0.md`. GNOME and KDE
interactive portal journeys remain unvalidated.

## Current non-goals

- exposing placeholders for unfinished features;
- infinite canvas;
- OCR;
- scrolling capture;
- screen recording;
- deep or semantic redaction;
- AI removal or automatic background removal;
- smart selection;
- global clipboard history;
- multi-page documents;
- Share/upload backend or collaboration;
- Pin action/window persistence;
- perspective transforms or freeform image distortion;
- turning Preview into a general-purpose design application.

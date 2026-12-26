# Shaula Algo Spec (Central Technical Blueprint)

See [spec/requirements.md](requirements.md) for product direction and [spec/performance.md](performance.md) for numeric budgets. This document keeps the locked engineering choices, runtime constraints, and recovery rules in one place.

## Executive Technical Summary

Shaula is a machine-first Wayland screenshot tool written in Blood, with Niri as its primary native integration environment and a generic Screenshot-portal route for other desktops. The product direction lives in [spec/requirements.md](requirements.md); this file keeps the implementation contracts that make the product deterministic, low-latency, and easy to automate.

## Decision Register

| ID | Decision | Status | Rationale |
| --- | --- | --- | --- |
| D-001 | Universal Wayland core, Niri-first integration | Locked | Keep capture, Preview, save, and copy mandatory while optimizing native integration for Niri. |
| D-002 | Agent-first CLI | Locked | Guarantee machine-readability via deterministic JSON contracts and error tokens. |
| D-003 | Meson + pinned Blood toolchain | Experiment ([ADR-0007](../docs/adr/0007-rewrite-in-blood.md)) | Single maintained build path with deterministic behavior and error handling. |
| D-004 | Hot-path isolation | Locked | Keep capture separate from non-essential work such as preview, history, and exports. |
| D-005 | Direct command orchestration | Locked | Keep capture startup simple and fast: the CLI owns orchestration and delegates only bounded work to short-lived helpers. |
| D-006 | Deterministic error taxonomy | Locked | Map every failure to specific `ERR_*` tokens and recovery actions. |
| D-007 | Performance gates | Locked | Keep the hot path inside the budgets in [spec/performance.md](performance.md). |

## MVP Capability Matrix

| Feature | Path | Status | Risk |
| --- | --- | --- | --- |
| Area capture | Verified `grim-wlroots` route or Screenshot portal picker | MVP | Native overlay timing and desktop-specific portal UX. |
| Fullscreen capture | Verified `grim-wlroots` route or Screenshot portal | MVP | Focused-output semantics and portal policy variance. |
| Window capture | Capability-gated | Deferred | Window/tile semantics and portal target support vary. |
| Selection overlay | `layer-shell` on native route; desktop picker on portal route | MVP | Input/focus edge cases and portal UI variance. |
| Clipboard export | Bundled long-lived GTK/GDK provider | MVP | Selection ownership lifetime and replacement correctness. |
| History store | File-backed | MVP | Storage availability and concurrent access. |

Current hidden/non-goal surfaces: Pin is not an exposed preview action, Share is
not wired to a backend, and screen recording is outside the screenshot product
scope.

## AGENT-FIRST CLI

Shaula is machine-first. `--json` emits one JSON object on stdout, every response includes `contract_version`, and every failure carries a deterministic `ERR_*` code. The public grammar is documented in [spec/architecture.md](architecture.md).

Command families:

- `capture`
- `preview`
- `config`
- `capabilities`
- `history`
- `clipboard`

## Runtime Constraint List

- `ext-image-copy-capture-v1` is a future migration path, not a public promise.
- Niri window vs tile identity remains capability-gated and must fail deterministically when unresolved.
- Portal or permission-mediated paths are automatically selected when no verified native route exists and may exceed the native hot-path budget.
- Optional integrations must never block capture completion.
- Selection and output-layout coordinates are logical compositor/output values
  until normalized; persisted PNG dimensions and preview edit tools operate on
  physical image pixels.

## Performance Budgets

See [spec/performance.md](performance.md) for the numeric targets. The only contract statement here is that the capture hot path must stay inside those budgets and avoid unnecessary allocations or blocking work.

## Uncertainty / Pending Verification List

- Focused output semantics through Niri/Wayland capability probing.
- Focused window identity and tile/window ambiguity through Niri IPC.
- Pixelate, blur, and solid-bar redaction determinism for QA/release gates.
- Ruler and color picker behavior across logical versus physical pixels and fractional output scale.

## Risk and Dependency Matrix

| ID | Risk / Dependency | Impact | Mitigation Strategy |
| :--- | :--- | :--- | :--- |
| R-001 | `wlr-screencopy` deprecation | Medium | Keep the migration path to `ext-image-copy-capture-v1` visible. |
| R-002 | Niri IPC breaking changes | High | Stable capability probing plus versioned internal IPC. |
| R-003 | Compiler/build-tool drift | High | Pin the Blood version in `workspace.blood` and its archives by hash; Blood is still before 0.1. |
| R-004 | Portal latency | Low | Use fallback-only paths and keep direct Niri capture primary. |
| R-005 | Fractional-scale coordinate drift | Medium | Normalize logical selection geometry before physical pixel edits and verify fixtures/manual Niri behavior. |
| R-006 | Overlay/capture timing on Wayland | Medium | Keep overlay helpers off the post-capture critical path and manually verify live/frozen captures on Niri. |

## References

- [Niri Repository](https://github.com/niri-wm/niri)
- [wlr-layer-shell-unstable-v1](https://wayland.app/protocols/wlr-layer-shell-unstable-v1)
- [wlr-screencopy-unstable-v1](https://wayland.app/protocols/wlr-screencopy-unstable-v1)
- [XDG Desktop Portal Screenshot](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.Screenshot.html)
- [Noctalia Plugin Protocol](https://github.com/noctalia/noctalia) (post-MVP integration)

## Technical Summary

This document is the locked implementation register. Product scope lives in [spec/requirements.md](requirements.md); performance lives in [spec/performance.md](performance.md); the rest of the folder breaks the contract surface down by subsystem.

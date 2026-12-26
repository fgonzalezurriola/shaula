# Shaula QA Scripts

Every script here is wired into Meson, release CI, or `./dev qa`.

## Meson `contract` tests (`./dev check`)

- `assert-command-compatibility.sh`: top-level commands with fake capture, Niri,
  clipboard, and notification processes. Uses `shaula-fake-capture`,
  built from `src/tools/fake_capture.blood` and never installed.
- `assert-install-contract.sh`: installer and installed payload.
- `assert-release-contract.sh`: version, manifest, and AUR consistency. Also run
  by `.github/workflows/release.yml`.

## Release archives

- `assert-release-archive.sh`: archive payload and architecture. Run by the
  release workflow.

## Non-intrusive QA (`./dev qa`)

- `assert-preflight-schema.sh`
- `test-failure-matrix.sh`
- `assert-exit-code-mapping.sh`

These need `jq` but no compositor session. Negative compositor checks use the
explicit `x11` token; Sway is supported through `grim` and is not a valid
unsupported-compositor fixture.

For overlay, capture, clipboard, GTK, Wayland, or Niri behavior changes, add a
targeted manual check through `./dev run ...`.

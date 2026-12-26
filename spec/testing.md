# Shaula Testing Strategy (Task 17)

See [spec/algo.md](algo.md) for the locked engineering decisions and [spec/performance.md](performance.md) for the budgets the tests protect.

## Scope

This document defines the deterministic QA strategy for Shaula.
[`scripts/qa/README.md`](../scripts/qa/README.md) lists every QA script and what
runs it. Behavior on a real compositor is checked manually with `./dev run ...`,
`./dev capture`, and `./dev all`; see
[`docs/wayland-runtime-test-plan.md`](../docs/wayland-runtime-test-plan.md).

## Test Matrix

### Current Gate (`./dev check`, `git diff --check`, `./dev qa`)

- `./dev check` builds everything and runs 4 Meson tests: `blood`, which is
  every unit test, and the `contract` tests `command-compatibility`,
  `install-contract`, and `release-contract`.
- Unit tests sit next to the code they check, in `test "…"` blocks of the
  `.blood` files. They cover logic that needs no desktop: parsers, the wire
  formats, the configuration, geometry, and the error inventory.
- `./dev lint` runs the Blood linter. Its advice is not a gate.
- `./dev sanitize-check` runs the unit tests under AddressSanitizer and
  UndefinedBehaviorSanitizer.
- `git diff --check` rejects whitespace errors.
- `./dev qa` runs preflight schema, failure matrix, and exit-code mapping checks
  directly.

Test an optimized build (`./dev release`) by hand before a release. An error at
the border with GTK can stay hidden in the development build.

### Top-level command compatibility (`scripts/qa/assert-command-compatibility.sh`)

- Forced non-interactive Area capture bypasses a deliberately missing overlay
  helper and completes through the deterministic fake capture backend.
- Clipboard forced-unavailable mapping remains `ERR_CLIPBOARD_UNAVAILABLE`, and
  copy/import preserves the Shaula clipboard-state round trip.
- `history show --id latest` resolves the newest retained entry.
- `config save` changes only the requested semantic value while preserving
  surrounding comments, inline comments, formatting, and unrelated custom
  values.
- Fake-Niri outputs/workspaces/windows normalize into focused IDs and output
  capture advice without touching the real desktop.
- `notify test --kind saved` retains the public grammar using a fake
  `notify-send`, and malformed overlay protocol output includes the required
  capture mode detail.

### Non-intrusive CLI contracts (`./dev qa`)

- Preflight and capabilities envelope schema checks
- Error-envelope and exit-code mapping checks
- Deterministic failure matrix without a real compositor

## Non-Interactive CI Rules

- All scripts use `set -euo pipefail`.
- Expected-failure paths are captured with `set +e` wrappers only where required.
- Scripts emit deterministic `ERR_*` tokens on hard failures.
- No manual acceptance steps are required.

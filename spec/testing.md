# Shaula Testing Strategy (Task 17)

See [spec/algo.md](algo.md) for the locked engineering decisions and [spec/performance.md](performance.md) for the budgets the tests protect.

## Scope

This document defines the deterministic QA strategy for Shaula.
[`scripts/qa/README.md`](../scripts/qa/README.md) lists every QA script and what
runs it. Behavior on a real compositor is checked manually with `./dev run ...`,
`./dev capture`, and `./dev all`; see
[`docs/wayland-runtime-test-plan.md`](../docs/wayland-runtime-test-plan.md).

## Test Matrix

### Current Gate (`./dev check`, strict checks, `git diff --check`, `./dev qa`)

- `./dev check` builds the production C application and runs the
  maintained C helper tests.
- `./dev strict-check` configures Meson with warnings as errors and runs the
  maintained tests.
- `./dev sanitize-check` runs the same tests under AddressSanitizer and
  UndefinedBehaviorSanitizer. It disables undefined-symbol rejection for Clang,
  matching the maintained CI compiler matrix.
- Each lane runs 11 Meson tests. The 8 `unit` tests are `runtime-process-exec`,
  `capabilities-runtime`, `shortcuts`, `shortcut-provider-core`,
  `settings-config`, `overlay-selection-session`, `preview-geometry`, and
  `noctalia-managed`. The 3 `contract` tests are `command-compatibility`,
  `install-contract`, and `release-contract`.
- `git diff --check` rejects whitespace errors.
- `./dev qa` runs preflight schema, failure matrix, and exit-code mapping checks
  directly.

### Top-level command compatibility (`scripts/qa/assert-command-compatibility.sh`)

- Forced non-interactive Area capture bypasses a deliberately missing overlay
  helper and completes through the deterministic C fake capture backend.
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

### Capability-runtime contract (`tests/unit/capabilities_runtime_test.c`)

- Fixed 32-bit backend-kind and status ABI values plus canonical immutable labels
- Invalid argument handling that resets caller-provided output to an invalid,
  clear non-owning decision
- Exact backend override trimming and matching, unknown-token fallthrough, and
  force-portal precedence
- Niri direct, wlroots grim/portal, generic-Wayland portal gating, unsupported
  compositor, and stub behavior
- Fixed grim candidate lookup without ownership transfer or executable-mode
  reinterpretation
- Caller-supplied portal availability/window overrides, including malformed and
  unavailable-window behavior
- Exact `gdbus call --session --timeout 2 --dest
  org.freedesktop.portal.Desktop --object-path
  /org/freedesktop/portal/desktop --method
  org.freedesktop.DBus.Properties.Get org.freedesktop.portal.Screenshot` argv
  for `version` and `AvailableTargets`
- Independent 2048-byte stdout/stderr limits and advisory absence for spawn,
  lookup, exit, signal, stream-limit, and parse failures
- Last-unsigned parsing and window capability bits `2` and `8`
- Complete capture-mode matrix and exact case-sensitive public/compatibility
  token behavior
- Ordered fallback count/index behavior for every backend kind
- Degraded-backend, overlay-bypass, portal-selection, previous-area, and
  portal-fallback mutation helpers, including malformed decision rejection
- Borrowed environment/compositor labels, immutable backend labels, no result
  allocation or cleanup, and no mutable global state
- Production integration through capture dispatch/lifecycle/guards/backend,
  preflight, capabilities output, and doctor using direct C headers

### Runtime process-execution contract (`tests/unit/runtime_process_exec_test.c`)

- Literal argv and shell metacharacters with no shell interpretation
- Binary stdout/stderr, embedded NUL bytes, nonzero exits, signals, and repeated
  output cleanup
- Concurrent 256 KiB stdout/stderr production without pipe deadlock
- Independent exact output limits, first-excess-byte failure, and empty output
  initialization on errors
- Parent-PATH command lookup under replacement environments, exact missing-PATH
  default, and skipped empty PATH components
- Direct `execve` behavior for slash-containing argv0, including rejection of
  executable text without a shebang rather than libc shell fallback
- Missing, non-executable, oversized-PATH, NULL argv, and empty-program
  classifications
- Binary stdin publication, exact file contents, nonzero consumer exits, ignored
  child output, and early-close SIGPIPE containment
- Production integration through the shared text adapter, replacement
  environments, command-specific exit mapping, and binary stdin behavior

### Non-intrusive CLI contracts (`./dev qa`)

- Preflight and capabilities envelope schema checks
- Error-envelope and exit-code mapping checks
- Deterministic failure matrix without a real compositor

## Non-Interactive CI Rules

- All scripts use `set -euo pipefail`.
- Expected-failure paths are captured with `set +e` wrappers only where required.
- Scripts emit deterministic `ERR_*` tokens on hard failures.
- No manual acceptance steps are required.

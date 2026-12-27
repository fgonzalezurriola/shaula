# Shaula Architecture Spec

See [spec/requirements.md](requirements.md) for product direction and [spec/algo.md](algo.md) for the locked engineering decisions.

## AGENT-FIRST CLI Contract

### Contract Versioning

- Contract identifier: `shaula-cli-contract`.
- `contract_version` is mandatory in every JSON response.
- Initial locked version for Task 3: `1.0.0`.
- Backward-compatible changes increment patch/minor, breaking changes increment major.

### Deterministic Machine-First Output Policy

- In `--json` mode, stdout emits exactly one valid JSON object.
- In `--json` mode, no human-only output is allowed on stdout.
- In `--json` mode, all machine-readable failures must include an `ERR_*` code.
- Field ordering in examples is canonical: `ok`, `contract_version`, `command`, `timestamp`, `result|error`, `warnings`.

### Deterministic CLI Grammar (v1)

```text
shaula <command-family> <command> [flags]

command-family := capture | preview | config | capabilities | history | clipboard | explore | settings | doctor | preflight | directory | setup | errors

capture command := quick | area | fullscreen | all-screens | window | previous-area
preview command := <file>
config command := show | init | niri-window-rule | niri-install
capabilities command := list
history command := list | show
clipboard command := copy-image | import-image
explore command := <none>
settings command := <none>
```

### Command Inventory and Required Flags

All commands below require `--json` for contract-compliant automation.

#### Capture family

- `shaula capture quick --json [--headless] [--copy] [--save] [--preview|--no-preview] [--output <path>] [--dry-run]`
- `shaula capture area --json [--headless] [--copy] [--save] [--preview|--no-preview] [--output <path>] [--dry-run]`
- `shaula capture fullscreen --json [--headless] [--copy] [--save] [--preview|--no-preview] [--output <path>]`
- `shaula capture all-screens --json [--headless] [--copy] [--save] [--preview|--no-preview] [--output <path>]`
- `shaula capture window --json [--headless] [--copy] [--save] [--preview|--no-preview] [--output <path>] [--window-id <id>]`
- `shaula capture previous-area --json [--headless] [--copy] [--save] [--preview|--no-preview] [--output <path>]`

#### Preview family

- `shaula preview <file> --json`

#### Config family

- `shaula config show --json`
- `shaula config init --json [--force] [--dry-run]`
- `shaula config niri-window-rule --json`
- `shaula config niri-install --json [--dry-run] [--path <path>]`

Preview defaults:

- `capture quick` and `capture area` launch post-capture preview by default.
- `capture fullscreen`, `capture all-screens`, `capture window`, and `capture previous-area` do not launch preview unless `--preview` is supplied.
- `--no-preview` disables preview explicitly. `--dry-run` never launches preview.
- `--headless` never launches preview; combined with `--preview` it returns `ERR_CLI_USAGE`.

Copy defaults:

- `capture quick`, `capture area`, `capture fullscreen`, and `capture all-screens` copy to the clipboard by default.
- `capture window` and `capture previous-area` copy only when `--copy` is supplied.
- `--headless` captures copy or save only when `--copy` or `--save` is supplied.

#### Capabilities family

- `shaula capabilities list --json`

#### Explore family

- `shaula explore --json [--brief]`

`explore` is read-only desktop inventory for agent visual loops. It never
captures pixels or mutates desktop state. On Niri it normalizes outputs,
workspaces, windows, focused IDs, and a recommended capture target. Window
titles are visible desktop metadata and may contain sensitive user content.

#### Settings family

- `shaula settings`
- `shaula settings --json`

Plain `settings` launches the GTK settings UI. `settings --json` is the
machine-readable discovery entry point for agents: it explains the safe command
flow, privacy constraints, and JSON paths without opening UI or capturing
pixels.

#### History family

- `shaula history list --json`
- `shaula history show --json --id <latest|N>` (`1` is the newest entry)

#### Clipboard family

- `shaula clipboard copy-image --json --input <path>`
- `shaula clipboard import-image --json [--output <path>]` (reads the current Wayland clipboard PNG)

### Stable JSON Response Shape

#### Success response (top-level required fields)

Required fields: `ok`, `contract_version`, `command`, `timestamp`, `result`.

```json
{
  "ok": true,
  "contract_version": "1.0.0",
  "command": "capture area",
  "timestamp": "2026-04-18T20:45:00Z",
  "result": {
    "mode": "area",
    "path": "/tmp/shaula/captures/20260418-204500.png",
    "mime": "image/png",
    "preview": {
      "attempted": true,
      "ok": true,
      "error": null,
      "action": "close",
      "copied": false,
      "saved": false,
      "saved_path": null
    }
  },
  "warnings": []
}
```

Capture success responses also include a top-level `preview` object. Preview
helper failures are degraded post-capture state and do not change a successful
capture into an error response.

Preview command success responses include the final user action:

```json
{
  "ok": true,
  "contract_version": "1.0.0",
  "command": "preview",
  "timestamp": "2026-04-18T20:45:00Z",
  "result": {
    "path": "/tmp/shaula/captures/20260418-204500.png",
    "closed": true,
    "action": "copy",
    "copied": true,
    "saved": false,
    "saved_path": null
  },
  "warnings": []
}
```

#### Error response (top-level required fields)

Required fields: `ok`, `contract_version`, `command`, `timestamp`, `error`.

```json
{
  "ok": false,
  "contract_version": "1.0.0",
  "command": "capture window",
  "timestamp": "2026-04-18T20:45:01Z",
  "error": {
    "code": "ERR_WINDOW_TARGET_UNRESOLVED",
    "message": "window target could not be resolved",
    "retryable": false,
    "details": {
      "mode": "window"
    }
  },
  "warnings": []
}
```

### Error Taxonomy (explicit `ERR_*`)

#### Error Taxonomy

- Canonical machine-readable source is `shaula errors list --json`.
- `src/core/errors.blood` owns the 33-entry inventory: exact ordering, messages,
  retryability, classes, recovery actions, exit codes, and retry budgets.
- Every failure must map deterministically as `error.code -> recovery action -> exit code`.
- Unknown, malformed, or otherwise unmapped codes resolve to the exact
  `ERR_UNKNOWN_UNMAPPED` record with stable exit code `99` and retry budget `0`.
- Retry policy is bounded and non-infinite: retry-limited records use budget `3`,
  degrade-to-portal uses budget `1`, and all others use `0`.
- Taxonomy lookup is explicit-length and byte-exact. It does not trim, fold case,
  accept prefixes/suffixes, normalize Unicode, or truncate at embedded NUL.
- Static taxonomy records and class/action tokens are borrowed immutable
  process-lifetime literals. Failure-class and recovery-action values use
  asserted 32-bit integers.
- `ERR_PREVIEW_RESULT_INVALID` is emitted by Preview service but is intentionally
  absent from the current compatibility fixture, so it preserves the existing
  unknown fallback and exit code `99`. `ERR_CAPABILITIES_PROBE_FAILED` remains a
  reserved architecture token rather than an invented table row until a runtime
  caller and compatibility contract exist.
- Degraded behavior is explicit and class-scoped (e.g. clipboard/history failures degrade pipeline output instead of crashing capture).

#### Capture `ERR_*`

- `ERR_CAPTURE_MODE_UNSUPPORTED`
- `ERR_CAPTURE_BACKEND_UNAVAILABLE`
- `ERR_WINDOW_TARGET_UNRESOLVED`
- `ERR_CAPTURE_TIMEOUT`
- `ERR_PREVIOUS_AREA_UNAVAILABLE`

#### Runtime coordination `ERR_*`

- `ERR_IPC_TIMEOUT`
- `ERR_CAPTURE_IN_PROGRESS`

#### Capabilities `ERR_*`

- `ERR_UNSUPPORTED_COMPOSITOR`
- `ERR_PREFLIGHT_ENV_NOT_READY`
- `ERR_CAPABILITIES_PROBE_FAILED`

#### History `ERR_*`

- `ERR_HISTORY_STORE_UNAVAILABLE`
- `ERR_HISTORY_ENTRY_NOT_FOUND`

#### Clipboard `ERR_*`

- `ERR_CLIPBOARD_UNAVAILABLE`
- `ERR_CLIPBOARD_IMPORT_INVALID`
- `ERR_CLIPBOARD_COPY_FAILED`

#### Preview `ERR_*`

- `ERR_PREVIEW_INPUT_INVALID`
- `ERR_PREVIEW_UNAVAILABLE`

#### Config `ERR_*`

- `ERR_CONFIG_UNREADABLE`
- `ERR_CONFIG_INVALID`

## Process Topology

Shaula v1 uses direct CLI orchestration with bounded helpers and strict hot-path isolation. `wl-copy` is the deliberate exception: it stays only while Shaula owns the current Wayland selection.

### Process Boundaries

- **CLI process**: Parses commands, resolves capabilities, enforces guards, owns capture lifecycle orchestration, and emits the final JSON envelope.
- **Overlay helper**: Handles selection UI/input only and exits after producing deterministic selection output.
- **Capture helper/backend process**: Performs compositor or portal capture work and returns normalized capture metadata.
- **Preview/settings helpers**: Native GTK processes launched only when requested; they own their UI lifecycle and exit independently.
- **Capture effect**: `shaula-overlay --strike` starts after the pixels are taken, starts the sound player, and ends on its own when both the picture and the sound are over. The CLI never waits for it, and its failures are silent.
- **Clipboard**: `wl-copy` takes one PNG or text, claims the Wayland selection, outlives the caller, and ends when something else is copied.
- **Runtime selection state**: Stores the last confirmed native area geometry independently from history so `previous-area` stays on the short capture path.

### Hot-Path Isolation Rule

- Native hot path is: `hotkey -> shaula CLI -> Shaula overlay selection (if needed) -> grim-wlroots -> artifact ready`.
- Portal hot path is: `hotkey -> shaula CLI -> desktop portal picker/request -> artifact ready`; it never launches the Shaula overlay.
- The capture path must work without plugin presence.
- Worker jobs and optional integrations must never block or delay hot-path completion.
- If a non-critical subsystem fails, the CLI returns deterministic `ERR_*` or degraded status while preserving capture completion when possible.

## Runtime Capture and Capability Enforcement

- Runtime capture backend success path must come from real runtime execution over a process boundary.
- Stub payload generation is allowed only for deterministic tests, never for productive runtime success.
- A forced stub backend (`SHAULA_CAPTURE_BACKEND=__stub__`) must fail deterministically with `ERR_CAPTURE_BACKEND_UNAVAILABLE` and must not leave output artifacts.
- `capabilities strict contract`: when `capabilities.capture.<mode>` is `false`, the related `capture <mode>` command must fail with `ERR_CAPTURE_MODE_UNSUPPORTED` before backend execution.
- Canonical productive backend identifiers are `grim-wlroots` and `portal-screenshot`. A route is advertised only when its prerequisite is verified; otherwise capability/preflight commands return deterministic unavailability.

## Capture Persistence and History Contract

- When `--output` is omitted and `--save` is not requested, capture writes an
  internal runtime artifact for preview/copy flows, not a user-visible saved
  screenshot.
- When `--save` is requested without `--output`, default capture output path is
  `~/Pictures/shaula` with `~/shaula` as the writable fallback.
- Invalid or non-writable explicit/default destinations resolve to deterministic
  `ERR_OUTPUT_PATH_INVALID`; copy-only runtime artifacts must not be reported as
  saved screenshots.
- `--headless` captures skip history and the recent-captures cache without a
  warning or partial result.
- History retention is Top-N 20 entries, newest-first, with deterministic trimming on write.
- `history show --id latest` resolves to the first retained entry and remains contract-stable.

## Configuration Contract

- Shaula resolves TOML config from `SHAULA_CONFIG_FILE`,
  `$XDG_CONFIG_HOME/shaula/config.toml`, then
  `$HOME/.config/shaula/config.toml`.
- Missing config is not an error and returns integrated defaults.
- Present unreadable config fails with `ERR_CONFIG_UNREADABLE`.
- Present invalid config fails with `ERR_CONFIG_INVALID`.
- Preview window identity is stable: app-id `dev.shaula.preview`, title
  `Shaula Preview`.
- `config niri-window-rule` renders a Niri `window-rule` for the preview app-id.
- `config niri-install` installs or replaces only Shaula's marked block in Niri
  config and creates a backup before changing an existing file.
- Shaula does not reload Niri automatically.

## Pre-Capture Guard Contract

- Before any capture backend execution, Shaula runs a precondition guard to avoid shell artifacts in resulting images.
- Guard behavior prefers explicit panel-hidden handshake when available.
- If handshake is unavailable, guard uses a bounded settle barrier fallback.
- Guard timeout maps to deterministic `ERR_CAPTURE_PRECONDITION_TIMEOUT`.
- Guard warning tokens are stable and machine-readable: `capture_precondition_panel_hidden_handshake`, `capture_precondition_settle_barrier`.

## Runtime Coordination Contract

Shaula has no resident daemon and no private Unix-socket command protocol. Each
CLI invocation resolves runtime state directly and launches only the helpers
needed for that command.

- `shaula doctor --json`, `shaula preflight --json`, and
  `shaula capabilities list --json` are the read-only health and discovery
  surfaces.
- Capture commands use a capture-session lock to reject overlapping hotkey
  invocations with `ERR_CAPTURE_IN_PROGRESS`.
- Helper process boundaries use command-specific argv, environment, and
  stdout/stderr contracts rather than a shared socket envelope.
- Helper timeouts map to deterministic command errors such as
  `ERR_IPC_TIMEOUT` where the external protocol itself timed out.
- Capture commands are never retried automatically because retries could create
  duplicate screenshots or unexpected portal prompts.

## Implementation Ownership Map

Everything is written in Blood. The public contracts above are implemented by
these modules; keep new work inside the existing owner instead of deciding the
same thing twice. [Blood Implementation Contract](blood-implementation.md) has
the rules for writing them.

### Packages

| Package | Folder | Builds | May depend on |
| --- | --- | --- | --- |
| `shaula` | `src/core` | the shared library of everything without a window | the Blood standard library only |
| `cli` | `src/cli` | `shaula`, also installed as `shaula-shortcut-provider` and `shaula-portal-screenshot` | `shaula` |
| `tools` | `src/tools` | `shaula-fake-capture`, for QA only | `shaula` |
| `ui` | `src/ui` | the only bindings to GTK, Pango, Cairo, and GDK Pixbuf | nothing |
| `overlay` | `src/overlay` | the overlay, part of `shaula-preview` | `shaula`, `ui`, gtk4-layer-shell |
| `windows` | `src/windows` | the launcher and Settings, part of `shaula-preview` | `shaula`, `ui` |
| `preview` | `src/preview` | `shaula-preview`, also installed as `shaula-overlay`, `shaula-launcher`, and `shaula-settings` | `shaula`, `ui`, `overlay`, `windows` |

Each program looks at the name it was started with, and the extra names are hard
links. `shaula` links only libc and libm: it speaks Wayland, D-Bus, PNG, and
JSON itself. Do not merge it with `shaula-preview`, or every command would load
GTK.

### Runtime decisions (`src/core`)

- `capabilities.blood` is the only place that picks the capture route, the
  supported modes, the fallbacks, and the focused output. Capture, preflight,
  capabilities, doctor, and explore read its answer and never probe again.
- The desktop's name comes from the first of `SHAULA_COMPOSITOR`, a present
  `NIRI_SOCKET`, the first entry of `XDG_CURRENT_DESKTOP`,
  `XDG_SESSION_DESKTOP`, and a present `WAYLAND_DISPLAY`. Protocols the
  compositor offers win over its name; the name decides only when no compositor
  answers or `SHAULA_COMPOSITOR` forces one.
- The focused output comes from `SHAULA_OVERLAY_OUTPUT_NAME`, then the only
  output, then the IPC tool of Niri, Sway, or Hyprland, then where the
  compositor places an invisible layer surface. An unexpected answer is no
  answer: not knowing it is never a public error.
- `session.blood` finds the Wayland session when the environment lacks it, and
  never guesses between two live compositors.
- `wayland.blood`, `bus.blood`, and `portal.blood` are the Wayland, D-Bus, and
  desktop-portal clients. `wire.blood` gives each exchange one deadline, so a
  silent peer cannot block a capture.
- `process.blood` is the only way to start a program. It takes an argument list,
  never a shell line, and a program ended by a signal reports 128 plus the
  signal.
- `paths.blood` owns the XDG and runtime locations and finds helpers: the
  environment override, the file next to the running program, then `PATH`.
- `env.blood` parses variables. A misspelled value counts as absent.

### Capture (`src/cli/capture.blood`)

- Reads the flags, refuses wrong ones before the desktop or a lock is touched,
  and reports every failure with its `ERR_*` code.
- Holds the capture lock (`store.blood`, `flock()` on `capture.lock`) until just
  before Preview. The kernel frees it when the process dies.
- Runs `grim`, `shaula-portal-screenshot`, or the overlay; crops a frozen frame
  in the same process with `picture.blood`; and checks that a whole PNG came out.
- `effect.blood` starts the capture effect. A frozen capture already has its
  pixels, so the effect starts before the crop; a live one starts it after the
  image is taken. `src/core/effect.blood` starts the one process that owns the
  picture and the sound player, for captures and for Settings, and ends an effect
  that is still playing before the next capture reads the desktop, so it never
  shows in an image. `effect.lock` holds both process ids while it plays.
- `store.blood` also owns the previous area, the history, the recent-captures
  cache, and the names of saved files.
- `overlay.blood` is both ends of the line `shaula-overlay` prints and of the
  JSON `shaula-preview` prints. Unknown Preview fields are ignored; a malformed
  overlay line is `ERR_OVERLAY_PROTOCOL_INVALID`.

### Other commands (`src/cli`)

- `main.blood` dispatches, prints the error envelope, and maps codes to exit
  statuses. `commands.blood` has config, history, clipboard, preview, notify,
  explore, and errors; `session.blood` has preflight, capabilities, and doctor;
  `setup.blood` has setup; `texts.blood` has the help and the agent skill.
- `errors.blood` is the only copy of the error inventory: order, message,
  retryability, class, recovery, exit status, and retry budget.
- `json.blood` writes public JSON field by field in the documented order and
  states the contract version and the release version.
- `config.blood` keeps one table with every key, its flag, and its position in
  the file. Saving patches the user's file, so comments and order survive;
  `files.blood` replaces files in one step and keeps the last five versions.
- `niri.blood` edits only the text between Shaula's markers. `noctalia.blood`
  integrates with Noctalia 4 and 5. `shortcuts.blood` owns the triggers, the
  portal provider, and the Niri fallback for Settings, setup, and
  `shaula shortcuts`.
- `clipboard.blood` and `notify.blood` drive `wl-copy`, `wl-paste`, and
  `notify-send`.

### Windows (`src/ui`, `src/overlay`, `src/windows`, `src/preview`)

- `ui` holds every foreign call. GTK callbacks only append to a fixed queue in C
  memory; `ui.Desk` turns it into one event at a time for ordinary Blood code,
  so no Blood value is ever shared with C.
- Callbacks from which GTK expects a `gboolean` return `i32`. A `bool` fills only
  the low byte, and GTK reads all four.
- `overlay/region.blood` decides what each pointer event does to the region and
  knows nothing of GTK; `overlay/main.blood` is the window and
  `overlay/paint.blood` draws it. `overlay/strike.blood` is the capture effect:
  it takes no input, puts a window on every screen that was captured, draws in
  small pieces so GTK repaints little, and flashes once per capture, because fast
  flashes can cause seizures.
- `preview/page.blood` is the document, its undo history, and what is chosen.
  `marks.blood`, `geometry.blood`, `grips.blood`, and `pixels.blood` are pure;
  `pointer.blood`, `text.blood`, and `commands.blood` turn input into edits;
  `canvas.blood` and `ink.blood` draw; `output.blood` saves, copies, and pastes;
  `compose.blood` adds images and space; `styles.blood` remembers tool styles
  between runs.

## Plugin Optionality Rule

- Noctalia integration is optional and non-blocking.
- Noctalia plugin availability must never be required for preflight or capture command execution.
- The plugin invokes validated Shaula CLI commands. Optional future shell IPC must remain bounded and outside core capture correctness.
- If Noctalia is absent or crashes, Shaula core capture flows remain fully operational and contract-compliant.

## Noctalia Optional Integration

### Scope (post-MVP, non-critical)

- Integration lives under `integrations/noctalia/shaula/` as an optional packaged bar widget.
- The widget invokes public Shaula CLI commands and does not implement screenshot logic itself.
- Integration is explicitly optional: capture core does not import, call, or wait for Noctalia plugin flows.

### Compatibility Contract

- Plugin actions map to public CLI commands such as `capture quick`,
  `capture area`, `capture fullscreen`, `capture all-screens`, `settings`, and
  `directory screenshots --open`.
- The widget owns only action-to-command translation; capture implementation
  remains exclusively in Shaula core.
- Capture commands keep their normal JSON and deterministic `ERR_*` contracts
  regardless of whether they were launched from a shell widget or a terminal.

### Failure Isolation and Non-Blocking Guarantees

- Plugin load or command-launch failures are isolated from the capture implementation.
- Capture hot path remains independent and works when the plugin is absent, disabled, or crashed.
- Noctalia-specific UI state must not add work to captures launched elsewhere.

### UI Backend Contract Rule
UI must only invoke validated CLI contracts; no direct backend capture calls.

# ADR 0006: Noctalia 5 integration through its plugin IPC

- Status: Accepted
- Date: 2026-12-10

## Context

Noctalia 5 is a native rewrite of the Quickshell-based Noctalia 4. It does not migrate Noctalia 4 settings, and both can be installed at once. Noctalia 4 keeps state in `~/.config/noctalia/settings.json` and `plugins.json` and loads QML plugins from `~/.config/noctalia/plugins/`. Noctalia 5 ignores all of that: it reads `~/.config/noctalia/*.toml` and loads Luau plugins from plugin sources.

Noctalia 5 merges every `.toml` file in `~/.config/noctalia/` alphabetically and replaces arrays wholesale. A Shaula drop-in file that set `[plugins].enabled` or a bar's widget list would erase the user's own lists. Its runtime changes go through `noctalia msg` into `~/.local/state/noctalia/settings.toml`, the layer its Settings window also writes. Both were checked against Noctalia 5.6.0 in an isolated nested session.

## Decision

`shaula setup --noctalia` integrates with the Noctalia that is running, preferring 5. With neither running it chooses Noctalia 5 when the `noctalia` executable exists, which Noctalia 4 does not ship. `SHAULA_NOCTALIA_VERSION=4|5` forces the choice.

Noctalia 4 keeps the existing behavior: a `.shaula-managed` plugin directory and validated, backed-up JSON edits.

Noctalia 5 changes only go through `noctalia msg`:

1. The release payload ships the plugin in `share/shaula/integrations/noctalia-v5/shaula/`. Setup registers that directory as the `shaula` path source, so package upgrades update the plugin in place without copying files.
2. Setup enables `fgonzalezurriola/shaula`. Noctalia writes the merged list, so the user's plugins stay enabled.
3. Setup adds `fgonzalezurriola/shaula:widget` to a bar unless any bar already shows it, directly or through a `[widget.<name>]` alias. It uses the position saved by the last removal, else the end of the first bar.
4. A hand-placed plugin with the same id in `~/.local/share/noctalia/plugins/shaula` overrides any source, so setup moves it to `~/.local/state/shaula/backups/`. A backup next to it would load as well.
5. Removal takes the widget out of every bar, saves its position in `~/.local/state/shaula/noctalia-widget.ini`, disables the plugin, and removes the source.

Shaula never writes `~/.config/noctalia/*.toml`.

Noctalia 5 reloads plugin sources live, so `./dev` never restarts it. Restarting through `qs` would start Noctalia 4 instead.

## Consequences

- A stopped Noctalia 5 cannot be configured. Setup reports `skipped` with instructions; the status token is `noctalia_not_running`. A rejected IPC call is `noctalia_ipc_failed`.
- The plugin needs `plugin_api = 42` (Noctalia 5.4) for content-height panels.
- Its `version` follows the Meson version, and the release contract checks it.
- Noctalia 4 leftovers are not removed when a user moves to Noctalia 5, because both can run on the same machine.

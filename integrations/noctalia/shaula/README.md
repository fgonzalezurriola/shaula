# Shaula Noctalia 4 Bar Widget

Minimal optional plugin for the Quickshell-based Noctalia 4. Noctalia 5 uses
the Luau plugin in `../noctalia-v5/shaula/` instead.

## Behavior

- Left click and right click open the Shaula menu.
- The menu exposes Quick Capture, Capture Area, fullscreen/current-monitor, all-screens, Settings, screenshots-folder, and bug-report actions.
- Settings launches `shaula settings`; Noctalia does not read or write Shaula config.
- No screenshot logic runs in Noctalia; every action calls the Shaula CLI.

Noctalia's base context menu disappears almost immediately after selecting an
action, so the widget intentionally does not add capture delays before invoking
Shaula commands.

## Manual Enable

If the installer could not safely edit Noctalia config, copy this directory to:

```sh
~/.config/noctalia/plugins/shaula/
```

Then enable the `shaula` plugin in Noctalia's plugin settings and add `plugin:shaula` to a bar section if Noctalia does not add it automatically.

On Noctalia 5, run `shaula setup --noctalia` while Noctalia is running, or:

```sh
noctalia msg plugins source add shaula path /usr/share/shaula/integrations/noctalia-v5
noctalia msg plugins enable fgonzalezurriola/shaula
```

Then add the Shaula widget to a bar from Noctalia's Settings.

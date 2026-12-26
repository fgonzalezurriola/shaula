# Blood Implementation Contract

The rules for Shaula's Blood code. Product behavior is defined by the other
files in `spec/`; [ADR-0007](../docs/adr/0007-rewrite-in-blood.md) records why
the project uses Blood and what it costs.

## Build and runtime

- `workspace.blood` pins the toolchain. Blood compiles and links two multi-call
  binaries (`shaula` for CLI/provider/portal-screenshot with no GTK, and
  `shaula-preview` for Preview/Overlay/Settings/Launcher with GTK 4), hardlinked
  to all seven manifest names; Meson installs the files and runs the contract
  scripts.
- Release builds use `--release --opt=s --lto=full` and target every x86-64 and
  AArch64 processor through `BLOOD_CPU`. Blood's default needs AVX2.
- Shaula remains a set of short-lived programs. Do not add a resident daemon
  without a new architectural decision.
- Programs are started with an argument list. Public behavior never depends on a
  shell.
- Helpers are found in one order: environment override, the file next to the
  running program, `PATH`.
- The CLI, JSON, helper protocols, configuration, performance budgets, and
  `ERR_*` codes stay authoritative across refactors.

## Packages and effects

- `src/core` has no window and no foreign code. The CLI and the two helpers
  without a window depend on it alone, so they start without loading GTK.
- All entry points of a program run under one `std.sys.Env` provider, and
  `ui.Desk<A>` stays a thin layer over `ui.DeskCore`. Otherwise Blood compiles the
  shared code once per provider or per window.
- Look at what a standard library function costs before using it in one place
  only: `$f` with a float adds 32 KB. Write it by hand only when that is a few
  lines and keeps every guarantee callers rely on. `decimal.blood` has the
  numbers.
- `needs { … }` states what a function may touch. Pure logic (geometry, parsing,
  serialization, selection) needs nothing, and that is what unit tests cover.
- Expected failures are typed. Public ones are `shaula.Refused` with a code from
  `errors.blood`; an unknown code becomes `ERR_UNKNOWN_UNMAPPED`.
- Absence is `Option`, never an empty string or a zero.
- Diagnostics go to stderr. A helper's stdout is protocol only.

## Foreign code

- Only `src/ui` and the layer-shell calls of `src/overlay` are foreign.
  `package.blood` lists the symbols each package may bind.
- C keeps what it owns. A `ui.Obj` is a handle that neither keeps nor frees its
  object; the module that creates something outside a widget tree frees it.
- A callback only writes to the queue in `desk.blood`. It never touches a Blood
  value and never calls back into the program.
- A `gboolean` that a callback returns is an `i32`. A Blood `bool` leaves the
  upper bytes of the register undefined, which works until the optimizer reuses
  them.
- Widgets are used on the main thread only.

## Operating-system resources

- Everything a peer can keep waiting has a deadline: D-Bus calls, Wayland
  round trips, helpers, and the clipboard.
- Child processes are always waited for or deliberately left behind.
- Temporary captures live in the runtime directory and are removed when the
  operation fails.
- The capture lock is released before Preview opens.
- Private lock, state, history, INI, and preview temporary files are created
  with `0600` file permissions (and `0700` parent directories where private) and
  `O_EXCL` / `O_NOFOLLOW` where required.
- User files are replaced in one step, after a backup.

## Images

- Sizes and pixel counts are checked before allocating.
- `picture.blood` reads and writes the PNG kinds screenshot tools produce. GDK
  Pixbuf reads every other format in Preview.
- The undo history shares pixels between steps; an edit makes a new picture and
  never changes one that history holds.

## Verification

Every code change runs:

```bash
./dev check
git diff --check
```

Also available:

```bash
./dev lint
./dev sanitize-check
```

Tests never change the user's configuration, clipboard, compositor, or
screenshots. GTK, Wayland, Niri, overlay, capture, and clipboard behavior is
checked by hand.

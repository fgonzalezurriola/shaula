# ADR 0007: Rewrite Shaula in Blood

- Status: Experiment on the `blood` branch, not accepted for `master`
- Date: 2026-12-26
- Supersedes, if accepted: ADR-0002

## Context

ADR-0002 moved Shaula from Zig to C and asks for a new ADR before another
change of language. This branch tries the whole program in Blood, a compiled
language with ownership checks, typed failures, and declared effects, to see
what it improves and what it costs.

## Decision

On this branch all production and test code is Blood. The public behavior is
the same: commands, JSON, `ERR_*` codes, exit statuses, configuration, helper
protocols, and the look of the windows.

- `shaula`, the portal helper, and the shortcut provider stop using GLib and
  link only libc. They have their own Wayland, D-Bus, and PNG code.
- The windows still use GTK 4, through bindings kept in one package.
- `shaula-crop-image` is gone. The CLI crops in its own process.
- Meson stays for installation, icons, and the contract tests.

## Consequences

Measured against the C version with link-time optimization, on the same machine:

| | C | Blood |
|---|---:|---:|
| Source lines without blanks and comments, tests apart | 33,176 | about 10,940 |
| Test lines | 2,012 | 183 |
| Installed programs | 8, 0.93 MB | 7, 5.97 MB |
| Release archive | 0.46 MB | 3.11 MB |
| Shared libraries loaded by `shaula` | 25 | 2 (libc, libm) |
| Clean release build | 5.5 s | 19.7 s |
| Clean development build | 3.0 s | 4.7 s |
| Rebuild after a one-line change | 0.3 to 0.5 s | 2.8 s |
| `shaula --version`, median of 300 | 3.3 ms | 1.2 ms |
| `shaula capabilities --json`, median of 300 | 3.8 ms | 1.7 ms |
| Peak memory of a short command | 6.9 MB | 3.4 MB |
| Full-screen capture, 2560x1440 | 268 ms | 202 ms |
| Frozen area capture, 2560x1440 | 240 ms | 90 ms |
| Overlay, first frame | 67 ms | 65 ms |
| Overlay over a frozen screen, first frame | 139 ms | 121 ms |
| Launcher, first frame | 81 ms | 86 ms |
| Settings, first frame | 215 ms | 199 ms |
| Preview of 2540x1400, first frame | 233 ms | 243 ms |
| Preview of 2540x1400, private memory | 49 MB | 53 MB |
| 120 pointer moves over that image, CPU time | 800 to 1,490 ms | 210 to 280 ms |
| Frames drawn during those moves | 14 to 17 | 57 to 63 |

Ryzen 5 4600H. Windows and captures were timed in a nested Niri with software
rendering, so compare the columns and do not read them as desktop figures.
Clean builds leave out Blood's own standard library, which the first build on a
machine compiles once, in 30 to 50 seconds.

Not every gain comes from the language. Preview answers the pointer faster
because it keeps the scaled screenshot between frames, where C scaled it again
every time. A frozen area capture no longer starts a second program to crop.
Short commands no longer load GLib. C could do all three. The shorter source is
partly the language and partly the rewrite, which also left out debug switches
and the toolbar's overflow layout. The tests cover less than the C ones did.

### Risks

- Blood is at version 0.0.22. Its syntax and standard library can change, and
  few people know it.
- The compiler is a 132 MB download that no distribution packages. It needs
  AVX2 on x86-64, Clang 16 or newer, and lld.
- The AArch64 build and the CI workflows were rewritten but not run.
- The compiler checks nothing at the border with GTK. The one serious bug found
  in the port was there: callbacks returned a one-byte `bool` where GTK reads
  four bytes, and text could not be typed in optimized builds.

## Returning to C

`master` keeps the C version. Nothing on disk changed format, so both versions
read the same configuration, history, and state.

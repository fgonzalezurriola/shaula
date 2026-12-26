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
  link only libc/libm. They have their own Wayland, D-Bus, and PNG code, and
  share one multi-call binary hardlinked under the three names.
- The four GTK 4 windows (`shaula-preview`, `shaula-overlay`, `shaula-settings`,
  `shaula-launcher`) share one multi-call binary hardlinked under the four
  names, through bindings kept in one package.
- `shaula-crop-image` is gone. The CLI crops in its own process.
- Meson stays for installation, icons, and the contract tests.

## Consequences

Measured on the same machine. The first Blood version had seven separate
programs built for speed (`--opt=3`). The current one has two, built for size.

| | C | Blood, first | Blood, current |
|---|---:|---:|---:|
| Source lines without blanks and comments, tests apart | 33,176 | about 10,940 | about 10,950 |
| Test lines | 2,012 | 183 | 183 |
| Installed programs | 0.93 MB | 5.97 MB | 2.43 MB |
| Machine code in them (`.text`) | 0.54 MB | 5.11 MB | 1.92 MB |
| Release archive | 0.46 MB | 3.11 MB | 1.35 MB |
| Shared libraries loaded by `shaula` | 25 | 2 (libc, libm) | 2 (libc, libm) |
| Clean release build | 6.4 s | 23.1 s | 15.2 s |
| Clean development build | 3.9 s | 4.3 s | 4.0 s |
| Rebuild after a one-line change | 0.5 s | 3.5 s | 2.2 s |
| `shaula --version`, median of 300 | 4.3 ms | 1.2 ms | 1.3 ms |
| `shaula capabilities --json`, median of 300 | 5.2 ms | 1.7 ms | 1.8 ms |
| Peak memory of `shaula --version` | 7.0 MB | 3.0 MB | 3.2 MB |
| Full-screen capture, 2560x1440 | 285 ms | 211 ms | 210 ms |
| Frozen area capture, 2560x1440 | 257 ms | 112 ms | 106 ms |
| Overlay, first frame | 66 ms | 68 ms | 66 ms |
| Launcher, first frame | 84 ms | 79 ms | 81 ms |
| Settings, first frame | 237 ms | 206 ms | 208 ms |
| Preview of 2540x1400, first frame | 225 ms | 243 ms | 249 ms |
| Preview of 2540x1400, private memory | 48 MB | 51 MB | 51 MB |
| 120 pointer moves over that image, CPU time | 840 to 1,130 ms | 230 to 270 ms | 230 to 260 ms |
| Frames drawn during those moves | 15 to 17 | 59 to 63 | 60 to 62 |

Ryzen 5 4600H, the three versions in random turns, or one after another for the
builds. Windows and captures were timed in a nested Niri with software
rendering, so compare the columns and do not read them as desktop figures.
Clean builds leave out Blood's own standard library, which the first build on a
machine compiles once, in 30 to 50 seconds.

### Size

- Each of the seven programs carried its own copy of the standard library, the
  runtime, and Shaula's shared code. Now `shaula` also is the shortcut provider
  and the portal helper, and `shaula-preview` also is the overlay, Settings, and
  the launcher. Each looks at the name it was started with. The names are hard
  links, and `shaula` still does not load GTK.
- `--opt=s` makes each program about a quarter smaller. Captures and drawing
  take the same time. Preview opens 2 to 6% later.
- An empty Blood program is 40 KB. In `shaula`, 0.44 MB is Shaula's code, 0.32 MB
  the standard library, and 0.14 MB the runtime. The C program gets the last two
  from 16 MB of shared libraries that desktops already have.
- That 0.44 MB is still twice the C code of the same three programs, 0.21 MB.
  Why was not studied function by function.

### Speed

Not every gain comes from the language. Preview answers the pointer faster
because it keeps the scaled screenshot between frames, where C scaled it again
every time. A frozen area capture no longer starts a second program to crop.
Short commands no longer load GLib. C could do all three. The shorter source is
partly the language and partly the rewrite, which also left out debug switches
and a toolbar overflow that never ran: the window cannot get narrower than the
full toolbar. The tests cover less than the C ones did.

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

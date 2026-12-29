# ADR 0007: Rewrite Shaula in Blood

- Status: Accepted for `master` in `v0.2.0`
- Date: 2026-12-26 (accepted 2026-12-29)
- Supersedes: ADR-0002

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

Measured in one session on the same machine. The first Blood version had seven
separate programs built for speed (`--opt=3`). The current one has two
multi-call binaries built for size (`--opt=s --lto=full`), after a review of
every C source folder and a second pass on size.

| | C | Blood, first | Blood, current |
|---|---:|---:|---:|
| Source lines without blanks and comments, tests apart | 33,176 | about 10,940 | 11,420 |
| Test lines | 2,012 | 183 | 183 |
| Installed programs | 0.93 MB | 5.97 MB | 2.15 MB |
| Machine code in them (`.text`) | 0.54 MB | 5.11 MB | 1.72 MB |
| Release archive | 0.46 MB | 3.10 MB | 1.18 MB |
| Shared libraries loaded by `shaula` | 25 | 2 (libc, libm) | 2 (libc, libm) |
| `shaula --version`, median of 300 | 5.6 ms | 1.2 ms | 1.3 ms |
| `shaula capabilities --json`, median of 300 | 6.4 ms | 1.7 ms | 1.8 ms |
| `shaula config show --json`, median of 300 | 5.7 ms | 1.5 ms | 1.4 ms |
| Peak memory of `shaula --version` | 6.5 MB | 2.8 MB | 2.8 MB |
| Full-screen capture, 2560x1440 | 310 ms | 232 ms | 214 ms |
| Frozen area capture, 2560x1440 | 244 ms | 92 ms | 104 ms |
| Overlay, first frame | 66 ms | 66 ms | 69 ms |
| Launcher, first frame | 79 ms | 75 ms | 77 ms |
| Settings, first frame | 231 ms | 233 ms | 211 ms |
| Preview of 2540x1400, first frame | 259 ms | 274 ms | 272 ms |
| Preview of 2540x1400, private memory | 45.5 MB | 48.2 MB | 48.1 MB |
| 120 pointer moves over that image, CPU time | 590 to 630 ms | 130 to 160 ms | 150 to 160 ms |
| Frames drawn during those moves | 10 | 24 to 27 | 23 to 24 |

Ryzen 5 4600H, the versions measured in random turns in the same session.
Windows and captures were timed in a nested Niri at 2560x1440 with software
rendering, so compare the columns and do not read them as desktop figures. A
clean release build takes about 12 s once Blood's own library is compiled, which
takes 30 to 50 s the first time on a machine.

### Size

- Each of the seven first programs carried its own copy of the standard library,
  the runtime, and Shaula's shared code. Two programs under seven names, built
  with `--opt=s`, brought 5.97 MB down to 2.43 MB. `shaula` still does not load
  GTK.
- The second pass brought that to 2.15 MB. Most of it came from standard library
  functions that a single call pulled in: reading and printing floats took 92 KB,
  removing a directory tree 31 KB, replacing text 26 KB, and copying a file
  19 KB. Small functions of our own do those jobs now. Sharing one event loop
  between the four windows saved 29 KB, and one environment provider in `shaula`
  20 KB.
- In `shaula`, 0.40 MB is Shaula's code, 0.25 MB the standard library, and
  0.15 MB the runtime. The C program gets the last two from 16 MB of shared
  libraries that desktops already have.
- That 0.40 MB is still twice the C code of the same three programs, 0.21 MB.
  Two of every five calls in it release memory: each early return frees what is
  alive at that point. Text values are 24 bytes and carry checks of their own.
  Shaula also has its own D-Bus, Wayland, and PNG code, which C takes from
  libraries.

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
- The port was not exact at first. The review found 17 more differences with C,
  most of them in rare cases. There may be others.

## Returning to C

Tag `v0.1.13` keeps the final C version. Both versions read the same
configuration, history, and state, with one exception: the `[effects]` section,
which Settings and `shaula config save` add once one of its keys differs from
the default. The C version refuses a file with it (`ERR_CONFIG_INVALID`), so
delete that section first before downgrading.

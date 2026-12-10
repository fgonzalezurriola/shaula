#include "commands.h"

#include "support.h"

#include <glib.h>
#include <stdio.h>

/*
 * Both documents are stored line by line because ISO C only guarantees string
 * literals up to 4095 bytes and -Wpedantic enforces that limit.
 */
static const char *const HELP_LINES[] = {
    "Shaula: capture, annotate, save, and copy screenshots on Wayland\n",
    "\n",
    "Usage: shaula [command] [options]\n",
    "\n",
    "AI agents: run `shaula --skills` for safe non-interactive recipes and\n",
    "`shaula settings --json` for machine-readable discovery.\n",
    "\n",
    "Graphical:\n",
    "  shaula                      Open the capture menu\n",
    "  launch | menu | run         Open the capture menu\n",
    "  settings                    Open Settings (--json prints agent discovery)\n",
    "  preview <file> --json       Open an image in Preview\n",
    "  setup                       Configure shortcuts and desktop integrations\n",
    "\n",
    "Capture:\n",
    "  shaula capture <mode> --json [flags]\n",
    "\n",
    "  Modes:\n",
    "    quick, area               Select a region, or pass --geometry\n",
    "    fullscreen, focused       Focused output, or pass --output-name\n",
    "    all-screens               Every output in one image\n",
    "    previous-area             Repeat the last selected region\n",
    "\n",
    "  Flags:\n",
    "    --json                    Required; print the result as JSON\n",
    "    --headless                For scripts and agents: no picker, Preview, copy,\n",
    "                              save, notification, or history entry\n",
    "    --output <path>           Write the PNG to this path\n",
    "    --output-name <name>      Capture this output (fullscreen, focused)\n",
    "    --geometry \"X,Y WxH\"      Capture this region without a picker (area, quick)\n",
    "    --copy, --no-copy         Copy the image to the clipboard, or do not\n",
    "    --save, --no-save         Save to the screenshots folder, or do not\n",
    "    --preview, --no-preview   Open Preview and wait for it, or do not\n",
    "    --no-notify               Do not show saved, copied, or error notifications\n",
    "    --dry-run                 Report the region only (area, quick, previous-area)\n",
    "\n",
    "  Defaults for copy, save, and preview come from the user's config.\n",
    "  --headless accepts --copy and --save, rejects --preview, and needs --geometry\n",
    "  for area and quick.\n",
    "  --headless, --output-name, and --geometry need the native grim backend.\n",
    "\n",
    "Discovery and utilities:\n",
    "  preflight --json            Check that this session can capture\n",
    "  capabilities list --json    List supported modes and the active backend\n",
    "  explore --json [--brief]    Describe outputs and windows; captures no pixels\n",
    "  doctor --json               Report runtime health\n",
    "  config show --json          Show the resolved configuration\n",
    "  shortcuts status --json     Show global shortcut state\n",
    "  history list --json         List recent captures\n",
    "  history show --id <latest|N> --json\n",
    "                              Show one entry; 1 is the newest\n",
    "  clipboard copy-image --input <png> --json\n",
    "  clipboard copy-text --text <text> --json\n",
    "  clipboard import-image --output <png> --json\n",
    "                              Save the clipboard image as a PNG\n",
    "  directory screenshots [--open] [--json]\n",
    "  errors list --json          List error codes and exit codes\n",
    "  notify test [--kind copied|saved|error]\n",
    "\n",
    "Other:\n",
    "  --help, -h, help            Show this help\n",
    "  --version, -V, version      Show the version\n",
    "  --skills, skills            Print an installable SKILL.md for AI agents\n",
};

/*
 * Public agent contract: stdout must stay a valid SKILL.md so it can be
 * redirected straight into a skills directory. Keep every recipe
 * non-interactive and in sync with the capture flags in capture/command.c.
 */
static const char *const SKILL_LINES[] = {
    "---\n",
    "name: shaula\n",
    "description: Take and locate screenshots on Linux Wayland with the shaula CLI. Use when you need to see the screen, capture a monitor or a screen region, list outputs and windows, or put an image or text on the clipboard.\n",
    "---\n",
    "\n",
    "# Shaula\n",
    "\n",
    "Shaula captures Wayland screenshots and reports results as JSON on stdout.\n",
    "\n",
    "## Capture safely\n",
    "\n",
    "Always pass `--headless`. It never opens a picker or Preview, shows no\n",
    "notification, and leaves the clipboard, screenshots folder, capture history,\n",
    "and recent-captures cache alone.\n",
    "\n",
    "```bash\n",
    "out=\"$(mktemp -d)/screen.png\"\n",
    "shaula capture fullscreen --json --headless --output \"$out\"\n",
    "```\n",
    "\n",
    "Check `.ok`, then read the PNG at `.result.path`. An existing file at\n",
    "`--output` is overwritten. Add `--copy` or `--save` only when the user asks.\n",
    "\n",
    "## Discover first\n",
    "\n",
    "These commands are read-only and capture no pixels:\n",
    "\n",
    "```bash\n",
    "shaula preflight --json                        # can this session capture?\n",
    "shaula capabilities list --json                # .result.backend, .result.capture\n",
    "shaula explore --json --brief                  # focused output, no window titles\n",
    "shaula explore --json | jq '.result.outputs'   # output names and geometry\n",
    "shaula explore --json                          # on Niri, also windows\n",
    "```\n",
    "\n",
    "Shaula finds the user's Wayland session even when your shell lacks\n",
    "`WAYLAND_DISPLAY`. If it still returns `ERR_UNSUPPORTED_COMPOSITOR`, the user\n",
    "has several sessions or none: ask which `wayland-N` to use and set it.\n",
    "\n",
    "## Choose a target\n",
    "\n",
    "Add `--json --headless --output \"$out\"` to each command:\n",
    "\n",
    "| Target | Command |\n",
    "| --- | --- |\n",
    "| Focused output | `shaula capture fullscreen` |\n",
    "| One monitor | `shaula capture fullscreen --output-name <OUTPUT>` |\n",
    "| One region | `shaula capture area --geometry \"X,Y WxH\"` |\n",
    "| All outputs | `shaula capture all-screens` |\n",
    "\n",
    "- `<OUTPUT>` is a `.result.outputs[].name` value, such as `eDP-1`.\n",
    "- `--geometry` uses global logical coordinates: add the output's `geometry.x`\n",
    "  and `geometry.y` to positions within it. Example: `--geometry \"1920,0 800x600\"`.\n",
    "- On scaled outputs the PNG can have more pixels than `WxH`.\n",
    "\n",
    "Example:\n",
    "\n",
    "```bash\n",
    "shaula capture area --geometry \"0,0 800x600\" --json --headless --output \"$out\"\n",
    "```\n",
    "\n",
    "## Avoid interactive commands\n",
    "\n",
    "- With `--headless`, `capture area` and `capture quick` return `ERR_CLI_USAGE`\n",
    "  without `--geometry`, and so does any capture with `--preview`.\n",
    "- To let the user select a region, and only when they ask, replace `--headless`\n",
    "  with `--no-preview --no-copy --no-save --no-notify` and omit `--geometry`.\n",
    "- `shaula`, `launch`, `menu`, `run`, `preview`, `setup`, and `settings` without\n",
    "  `--json` open windows or prompts. Run them only when the user asks.\n",
    "- When `.result.backend` is `portal-screenshot` (GNOME, KDE), `--headless`,\n",
    "  `--geometry`, and `--output-name` fail with `ERR_CAPTURE_MODE_UNSUPPORTED`.\n",
    "  Tell the user that the desktop may ask for permission, then run\n",
    "  `capture fullscreen` or `all-screens` with those four `--no-*` flags.\n",
    "\n",
    "## Utilities\n",
    "\n",
    "```bash\n",
    "shaula history list --json\n",
    "shaula history show --id latest --json         # or an .entries[].id; 1 is newest\n",
    "shaula doctor --json\n",
    "shaula config show --json\n",
    "shaula errors list --json\n",
    "```\n",
    "\n",
    "These replace the user's clipboard, so run them only when asked:\n",
    "\n",
    "```bash\n",
    "shaula clipboard copy-image --input \"$out\" --json\n",
    "shaula clipboard copy-text --text \"hello\" --json\n",
    "```\n",
    "\n",
    "This reads the user's clipboard image into a PNG, so run it only when asked:\n",
    "\n",
    "```bash\n",
    "shaula clipboard import-image --output \"$out\" --json\n",
    "```\n",
    "\n",
    "## Read the JSON\n",
    "\n",
    "- `.ok`: `true` on success.\n",
    "- `.result.path`: the captured PNG.\n",
    "- `.error.code`: a stable `ERR_*` code. `.error.message` explains it.\n",
    "- `.error.retryable`: when `true`, retry once or twice at most. When `false`,\n",
    "  change the command or ask the user.\n",
    "- `.warnings`: non-fatal problems. The capture is still usable.\n",
    "  `focused_output_unavailable` means the PNG shows every output; pass\n",
    "  `--output-name` to capture one, except on the portal backend.\n",
    "- Exit code: `0` on success; `shaula errors list --json` maps the others.\n",
    "\n",
    "An unknown output name or a region outside every output can fail with\n",
    "`ERR_CAPTURE_BACKEND_UNAVAILABLE`. Check `explore` before retrying.\n",
    "\n",
    "## Respect privacy\n",
    "\n",
    "- Screenshots can show anything on screen. Capture the smallest useful target.\n",
    "- `explore` captures no pixels, but window titles can contain sensitive text.\n",
    "  Use `--brief` unless you need full window titles.\n",
    "- Shaula keeps screenshots on this machine. Without `--headless`, each capture\n",
    "  is listed in local history and copied to a small recent-captures cache, even\n",
    "  with `--no-save`.\n",
    "\n",
    "## Install this skill\n",
    "\n",
    "```bash\n",
    "mkdir -p ~/.agents/skills/shaula && shaula --skills > ~/.agents/skills/shaula/SKILL.md\n",
    "```\n",
};

static void write_lines(const char *const *lines, gsize count) {
  for (gsize i = 0; i < count; i++)
    (void)fputs(lines[i], stdout);
}

/* Meta commands print plain text; extra arguments return ERR_CLI_USAGE. */
int shaula_help_command_run(int argc, char **argv) {
  (void)argv;
  if (argc != 2)
    return shaula_command_write_error("help", "ERR_CLI_USAGE",
                                      "usage: shaula --help", "{}");
  write_lines(HELP_LINES, G_N_ELEMENTS(HELP_LINES));
  return 0;
}

int shaula_version_command_run(int argc, char **argv) {
  (void)argv;
  if (argc != 2)
    return shaula_command_write_error("version", "ERR_CLI_USAGE",
                                      "usage: shaula --version", "{}");
  (void)fputs("shaula " SHAULA_VERSION "\n", stdout);
  return 0;
}

int shaula_skills_command_run(int argc, char **argv) {
  (void)argv;
  if (argc != 2)
    return shaula_command_write_error("skills", "ERR_CLI_USAGE",
                                      "usage: shaula --skills", "{}");
  write_lines(SKILL_LINES, G_N_ELEMENTS(SKILL_LINES));
  return 0;
}

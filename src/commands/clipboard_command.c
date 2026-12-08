#include "commands.h"

#include "clipboard/clipboard.h"
#include "runtime/capture_state.h"
#include "runtime/save_destination.h"
#include "support.h"

#include <glib.h>
#include <string.h>

/*
 * A clipboard tool that is disabled or cannot start is always
 * ERR_CLIPBOARD_UNAVAILABLE; other failures use the caller's operation code.
 */
static int clipboard_status_error(const char *command, const char *failure_code,
                                  const char *message,
                                  ShaulaClipboardStatus status) {
  g_autofree char *details = g_strdup_printf(
      "{\"provider_status\":\"%s\"}",
      shaula_clipboard_status_token(status));
  if (status == SHAULA_CLIPBOARD_STATUS_UNAVAILABLE ||
      status == SHAULA_CLIPBOARD_STATUS_SPAWN_FAILED)
    return shaula_command_write_error(
        command, "ERR_CLIPBOARD_UNAVAILABLE",
        "clipboard backend is unavailable", details);
  return shaula_command_write_error(command, failure_code, message, details);
}

/*
 * Imports without --output are temporary captures, so they share the runtime
 * capture directory and its stale-file cleanup.
 */
static char *import_default_path(void) {
  g_autofree char *directory = shaula_capture_state_capture_directory();
  return shaula_save_unique_path_new(directory, "imported-{datetime}", NULL,
                                     NULL);
}

int shaula_clipboard_command_run(int argc, char **argv) {
  if (argc < 4)
    return shaula_command_write_error(
        "clipboard", "ERR_CLI_USAGE",
        "usage: shaula clipboard <copy-image|copy-text|import-image> --json",
        "{}");

  const char *subcommand = argv[2];
  gboolean json = FALSE;
  const char *input = NULL;
  const char *output = NULL;
  const char *text = NULL;
  for (int i = 3; i < argc; i++) {
    if (g_str_equal(argv[i], "--json"))
      json = TRUE;
    else if (g_str_equal(argv[i], "--input") && i + 1 < argc)
      input = argv[++i];
    else if (g_str_equal(argv[i], "--output") && i + 1 < argc)
      output = argv[++i];
    else if (g_str_equal(argv[i], "--text") && i + 1 < argc)
      text = argv[++i];
    else
      return shaula_command_write_error("clipboard", "ERR_CLI_USAGE",
                                        "unsupported flag", "{}");
  }
  if (!json)
    return shaula_command_write_error("clipboard", "ERR_CLI_USAGE",
                                      "--json is required", "{}");
  if (!g_str_equal(subcommand, "copy-image") &&
      !g_str_equal(subcommand, "copy-text") &&
      !g_str_equal(subcommand, "import-image"))
    return shaula_command_write_error(
        "clipboard", "ERR_CLI_USAGE", "unsupported clipboard subcommand",
        "{}");

  if (g_str_equal(subcommand, "copy-image")) {
    if (input == NULL)
      return shaula_command_write_error("clipboard copy-image",
                                        "ERR_CLI_USAGE",
                                        "--input is required", "{}");
    ShaulaClipboardStatus status = shaula_clipboard_publish_png_file(input);
    if (status != SHAULA_CLIPBOARD_STATUS_OK)
      return clipboard_status_error("clipboard copy-image",
                                    "ERR_CLIPBOARD_COPY_FAILED",
                                    "clipboard image copy failed", status);

    g_autofree char *input_json = shaula_command_json_string(input);
    g_autofree char *result = g_strdup_printf(
        "{\"input\":%s,\"copied\":true,\"provider\":\"shaula\"}",
        input_json);
    return shaula_command_write_success("clipboard copy-image", result, "[]");
  }

  if (g_str_equal(subcommand, "copy-text")) {
    if ((text == NULL) == (input == NULL))
      return shaula_command_write_error(
          "clipboard copy-text", "ERR_CLI_USAGE",
          "exactly one of --text or --input is required", "{}");
    g_autofree char *file_text = NULL;
    gsize length = 0U;
    if (input != NULL) {
      if (!g_file_get_contents(input, &file_text, &length, NULL) ||
          length == 0U)
        return shaula_command_write_error(
            "clipboard copy-text", "ERR_CLIPBOARD_COPY_FAILED",
            "clipboard text copy failed", "{\"input\":\"unreadable\"}");
      text = file_text;
    } else {
      length = strlen(text);
    }
    ShaulaClipboardStatus status =
        shaula_clipboard_publish_text(text, length);
    if (status != SHAULA_CLIPBOARD_STATUS_OK)
      return clipboard_status_error("clipboard copy-text",
                                    "ERR_CLIPBOARD_COPY_FAILED",
                                    "clipboard text copy failed", status);
    g_autofree char *result = g_strdup_printf(
        "{\"copied\":true,\"bytes\":%zu,\"provider\":\"shaula\"}",
        (size_t)length);
    return shaula_command_write_success("clipboard copy-text", result, "[]");
  }

  g_autofree char *resolved =
      output != NULL ? g_strdup(output) : import_default_path();
  if (resolved == NULL)
    return shaula_command_write_error(
        "clipboard import-image", "ERR_CLIPBOARD_IMPORT_INVALID",
        "clipboard image import failed", "{\"output\":\"unavailable\"}");
  ShaulaClipboardStatus status = shaula_clipboard_read_png_to_file(resolved);
  if (status != SHAULA_CLIPBOARD_STATUS_OK)
    return clipboard_status_error("clipboard import-image",
                                  "ERR_CLIPBOARD_IMPORT_INVALID",
                                  "clipboard image import failed", status);

  g_autofree char *path_json = shaula_command_json_string(resolved);
  g_autofree char *result = g_strdup_printf("{\"path\":%s}", path_json);
  return shaula_command_write_success("clipboard import-image", result, "[]");
}

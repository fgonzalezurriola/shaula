#include "commands.h"

#include "runtime/helper_resolution.h"
#include "runtime/process_exec.h"
#include "support.h"

#include <glib.h>

/* Advertised captures must never wait for a person or leave desktop state
 * behind. `capture_area` is the exception: it opens a picker, which --headless
 * rejects with ERR_CLI_USAGE, so it lists the individual opt-outs instead. */
#define AGENT_CAPTURE_FLAGS "--headless"
#define PICKER_CAPTURE_FLAGS "--no-preview --no-copy --no-save --no-notify"

int shaula_settings_command_run(int argc, char **argv) {
  if (argc == 3 && g_str_equal(argv[2], "--json")) {
    return shaula_command_write_success(
        "settings",
        "{\"purpose\":\"shaula_agent_discovery\",\"human_ui\":\"shaula "
        "settings\",\"privacy\":{\"explore_captures_pixels\":false,"
        "\"capture_captures_pixels\":true,\"window_titles_may_be_sensitive\":"
        "true,\"screenshots_stay_local_by_default\":true},"
        "\"recommended_flow\":[\"shaula settings --json\",\"shaula doctor "
        "--json\",\"shaula shortcuts status --json\",\"shaula capabilities "
        "list --json\",\"shaula explore "
        "--json --brief\",\"shaula capture fullscreen --json "
        AGENT_CAPTURE_FLAGS
        "\"],\"commands\":{\"help\":\"shaula --help\",\"skills\":\"shaula "
        "--skills\",\"discover\":\"shaula settings --json\","
        "\"health\":\"shaula doctor --json\",\"capabilities\":"
        "\"shaula capabilities list --json\",\"shortcut_status\":\"shaula "
        "shortcuts status --json\",\"desktop_inventory\":\"shaula "
        "explore --json [--brief]\",\"capture_current_output\":\"shaula "
        "capture fullscreen --json " AGENT_CAPTURE_FLAGS
        "\",\"capture_output\":\"shaula capture fullscreen --output-name "
        "<OUTPUT> --json " AGENT_CAPTURE_FLAGS
        "\",\"capture_region\":\"shaula capture area --geometry "
        "\\\"X,Y WxH\\\" --json " AGENT_CAPTURE_FLAGS
        "\",\"capture_all_outputs\":\"shaula capture all-screens --json "
        AGENT_CAPTURE_FLAGS
        "\",\"capture_area\":\"shaula capture area --json "
        PICKER_CAPTURE_FLAGS "\","
        "\"open_settings_ui\":\"shaula settings\"},\"json_contract\":{"
        "\"success_path\":\".result\",\"error_code_path\":\".error.code\","
        "\"warnings_path\":\".warnings\",\"capture_path\":\".result.path "
        "// .path\",\"recommended_capture_path\":"
        "\".result.recommended_capture\"}}",
        "[]");
  }
  const gboolean setup_mode =
      argc == 3 && g_str_equal(argv[2], "--setup");
  if (argc != 2 && !setup_mode)
    return shaula_command_write_error(
        "settings", "ERR_CLI_USAGE",
        "usage: shaula settings [--json|--setup]", "{}");

  g_autofree char *helper =
      shaula_executable_resolve_helper("SHAULA_SETTINGS_HELPER_BIN",
                                       "shaula-settings");
  if (helper == NULL)
    return shaula_command_write_error("settings", "ERR_SETTINGS_UNAVAILABLE",
                                      "settings helper is unavailable", "{}");

  const char *helper_argv[] = {helper, setup_mode ? "--setup" : NULL, NULL};
  int exit_code = 0;
  if (shaula_process_run_sync((const char *const *)helper_argv, NULL, NULL,
                              NULL, &exit_code) != SHAULA_PROCESS_STATUS_OK ||
      exit_code != 0)
    return shaula_command_write_error("settings", "ERR_SETTINGS_UNAVAILABLE",
                                      "settings helper is unavailable", "{}");
  return 0;
}

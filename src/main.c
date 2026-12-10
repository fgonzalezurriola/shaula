#include "capture/command.h"
#include "commands/commands.h"
#include "commands/support.h"
#include "runtime/session_env.h"

#include <glib.h>

typedef int (*ShaulaCommandRun)(int argc, char **argv);

typedef struct {
  const char *family;
  ShaulaCommandRun run;
} ShaulaCommandFamily;

static const ShaulaCommandFamily COMMAND_FAMILIES[] = {
    {"preflight", shaula_preflight_command_run},
    {"capabilities", shaula_capabilities_command_run},
    {"errors", shaula_errors_command_run},
    {"settings", shaula_settings_command_run},
    {"shortcuts", shaula_shortcuts_command_run},
    {"launch", shaula_launch_command_run},
    {"menu", shaula_launch_command_run},
    {"run", shaula_launch_command_run},
    {"config", shaula_config_command_run},
    {"preview", shaula_preview_command_run},
    {"directory", shaula_directory_command_run},
    {"history", shaula_history_command_run},
    {"clipboard", shaula_clipboard_command_run},
    {"explore", shaula_explore_command_run},
    {"doctor", shaula_doctor_command_run},
    {"setup", shaula_setup_command_run},
    {"notify", shaula_notify_command_run},
    {"capture", shaula_capture_command_run},
    {"help", shaula_help_command_run},
    {"--help", shaula_help_command_run},
    {"-h", shaula_help_command_run},
    {"version", shaula_version_command_run},
    {"--version", shaula_version_command_run},
    {"-V", shaula_version_command_run},
    {"skills", shaula_skills_command_run},
    {"--skills", shaula_skills_command_run},
};

int main(int argc, char **argv) {
  /* Before anything else: it calls setenv() and must precede every thread. */
  shaula_session_env_adopt();

  if (argc < 2) {
    char *launch_argv[] = {argv[0], "launch", NULL};
    return shaula_launch_command_run(2, launch_argv);
  }

  for (gsize i = 0; i < G_N_ELEMENTS(COMMAND_FAMILIES); i++) {
    if (g_str_equal(argv[1], COMMAND_FAMILIES[i].family))
      return COMMAND_FAMILIES[i].run(argc, argv);
  }

  return shaula_command_write_error(argv[1], "ERR_CLI_USAGE",
                                    "unsupported command family; use `shaula` "
                                    "or `shaula menu` for the graphical menu, "
                                    "or `shaula --help` for CLI usage",
                                    "{}");
}

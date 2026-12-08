capabilities_runtime_test = executable(
  'capabilities-runtime-test',
  'capabilities_runtime_test.c',
  dependencies: [shaula_capabilities_runtime_dep, glib_dep],
)

test(
  'capabilities-runtime',
  capabilities_runtime_test,
  suite: ['unit'],
)

preview_geometry_test = executable(
  'preview-geometry-test',
  'preview_geometry_test.c',
  dependencies: shaula_preview_geometry_dep,
)

test(
  'preview-geometry',
  preview_geometry_test,
  suite: ['unit'],
)

overlay_selection_session_test = executable(
  'overlay-selection-session-test',
  'overlay_selection_session_test.c',
  dependencies: shaula_overlay_selection_dep,
)

test(
  'overlay-selection-session',
  overlay_selection_session_test,
  suite: ['unit'],
)

settings_config_test = executable(
  'settings-config-test',
  'settings_config_test.c',
  dependencies: shaula_settings_config_dep,
)

test(
  'settings-config',
  settings_config_test,
  suite: ['unit'],
)

noctalia_managed_test = executable(
  'noctalia-managed-test',
  'noctalia_managed_test.c',
  dependencies: [shaula_config_dep, json_glib_dep],
)

test(
  'noctalia-managed',
  noctalia_managed_test,
  suite: ['unit'],
)

runtime_process_exec_test = executable(
  'runtime-process-exec-test',
  'runtime_process_exec_test.c',
  dependencies: shaula_runtime_dep,
)

test(
  'runtime-process-exec',
  runtime_process_exec_test,
  suite: ['unit'],
)

shortcuts_test = executable(
  'shortcuts-test',
  'shortcuts_test.c',
  dependencies: shaula_shortcuts_dep,
)

test(
  'shortcuts',
  shortcuts_test,
  suite: ['unit'],
)

shortcut_provider_core_test = executable(
  'shortcut-provider-core-test',
  'shortcut_provider_core_test.c',
  dependencies: shaula_shortcuts_dep,
)

test(
  'shortcut-provider-core',
  shortcut_provider_core_test,
  suite: ['unit'],
)

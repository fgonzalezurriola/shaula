shaula_clipboard_c = static_library(
  'shaula-clipboard-c',
  'clipboard.c',
  include_directories: include_directories('..'),
  dependencies: [glib_dep, shaula_runtime_dep],
  install: false,
)

shaula_clipboard_dep = declare_dependency(
  link_with: shaula_clipboard_c,
  include_directories: include_directories('..'),
  dependencies: [glib_dep, shaula_runtime_dep],
)

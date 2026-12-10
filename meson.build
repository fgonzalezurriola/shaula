project(
  'shaula',
  'c',
  version: '0.1.13',
  meson_version: '>=1.3.0',
  default_options: [
    'c_std=c11',
    'warning_level=3',
  ],
)

cc = meson.get_compiler('c')
fs = import('fs')

shaula_warning_args = cc.get_supported_arguments(
  '-Wpedantic',
  '-Wstrict-prototypes',
  '-Wmissing-prototypes',
  '-Wconversion',
  '-Wsign-conversion',
  '-Wshadow',
)
add_project_arguments(shaula_warning_args, language: 'c')
# `shaula --version` must match the release version gated by CI.
add_project_arguments(
  '-DSHAULA_VERSION="@0@"'.format(meson.project_version()),
  language: 'c',
)

# Existing GTK helpers retain their historical warning surface while strict
# warnings remain enabled for the smaller runtime modules.
shaula_existing_helper_warning_args = [
  '-Wno-deprecated-declarations',
  '-Wno-pedantic',
  '-Wno-conversion',
  '-Wno-sign-conversion',
]

glib_dep = dependency('glib-2.0')
gio_dep = dependency('gio-2.0')
gtk_dep = dependency('gtk4')
gdk_pixbuf_dep = dependency('gdk-pixbuf-2.0')
json_glib_dep = dependency('json-glib-1.0')
cairo_dep = dependency('cairo')
pango_cairo_dep = dependency('pangocairo')
layer_shell_dep = dependency('gtk4-layer-shell-0')
wayland_client_dep = dependency('wayland-client')
math_dep = cc.find_library('m', required: true)

shaula_capabilities_include = include_directories('src')
shaula_cli_include = include_directories('src')
shaula_compositor_include = include_directories('src')
shaula_core_include = include_directories('src/core')
shaula_errors_include = include_directories('src')
shaula_explore_include = include_directories('src')
shaula_notify_include = include_directories('src')
shaula_overlay_include = include_directories('src/overlay')
shaula_preflight_include = include_directories('src')
shaula_preview_include = include_directories('src/preview')
shaula_runtime_include = include_directories('src/runtime')
shaula_settings_include = include_directories('src/settings')
shaula_shortcuts_include = include_directories('src')

subdir('src/cli')
subdir('src/core')
subdir('src/errors')
subdir('src/notify')
subdir('src/runtime')
subdir('src/clipboard')
subdir('src/preview')
subdir('src/compositor')
subdir('src/explore')
subdir('src/capabilities')
subdir('src/preflight')
subdir('src/config')
subdir('src/shortcuts')
subdir('src/settings')
subdir('src/commands')
subdir('src/overlay')
subdir('src/capture')

shaula_exe = executable(
  'shaula',
  'src/main.c',
  dependencies: [
    glib_dep,
    shaula_commands_dep,
    shaula_capture_command_dep,
  ],
  install: true,
)

install_data(
  'data/shaula.desktop',
  install_dir: get_option('datadir') / 'applications',
)
install_data(
  'data/release-manifest.txt',
  install_dir: get_option('datadir') / 'shaula',
)
rsvg_convert = find_program('rsvg-convert', required: true)
shaula_app_icon = files('src/preview/icons/hicolor/scalable/apps/shaula.svg')
foreach icon_size : ['48', '64', '128', '256', '512']
  shaula_icon_size = icon_size
  subdir('src/preview/icons/hicolor/' + icon_size + 'x' + icon_size + '/apps')
endforeach
install_subdir(
  'src/preview/icons/hicolor/scalable/apps',
  install_dir: get_option('datadir') / 'icons' / 'hicolor' / 'scalable',
)
install_subdir(
  'src/preview/icons/hicolor/scalable/actions',
  install_dir: get_option('datadir') / 'icons' / 'hicolor' / 'scalable',
)
install_subdir(
  'integrations/noctalia/shaula',
  install_dir: get_option('datadir') / 'shaula' / 'integrations' / 'noctalia',
)
install_subdir(
  'integrations/noctalia-v5/shaula',
  install_dir: get_option('datadir') / 'shaula' / 'integrations' / 'noctalia-v5',
)

subdir('tests/unit')
subdir('scripts/qa')

summary(
  {
    'Build system': 'Meson',
    'Tests': true,
    'GLib': glib_dep.version(),
    'GIO': gio_dep.version(),
    'GTK': gtk_dep.version(),
    'GDK Pixbuf': gdk_pixbuf_dep.version(),
    'JSON-GLib': json_glib_dep.version(),
    'Cairo': cairo_dep.version(),
    'Pango/Cairo': pango_cairo_dep.version(),
    'GTK4 layer shell': layer_shell_dep.version(),
  },
  section: 'Shaula',
  bool_yn: true,
)

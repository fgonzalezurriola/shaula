wayland_scanner = find_program('wayland-scanner', native: true)
wayland_protocols_dir = dependency('wayland-protocols').get_variable('pkgdatadir')
# The vendored layer-shell XML is not part of wayland-protocols. It refers to
# xdg_popup, so xdg-shell is generated as well.
shaula_wayland_protocol_sources = []
foreach protocol_xml : [
  wayland_protocols_dir / 'stable/xdg-shell/xdg-shell.xml',
  wayland_protocols_dir / 'unstable/xdg-output/xdg-output-unstable-v1.xml',
  meson.current_source_dir() / 'protocols/wlr-layer-shell-unstable-v1.xml',
]
  protocol_name = fs.stem(protocol_xml)
  shaula_wayland_protocol_sources += [
    custom_target(
      protocol_name + '-client-protocol.h',
      input: protocol_xml,
      output: protocol_name + '-client-protocol.h',
      command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
    ),
    custom_target(
      protocol_name + '-protocol.c',
      input: protocol_xml,
      output: protocol_name + '-protocol.c',
      command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
    ),
  ]
endforeach

shaula_compositor_runtime_c = static_library(
  'shaula-compositor-runtime-c',
  'runtime.c',
  'focused_output.c',
  'wayland_session.c',
  shaula_wayland_protocol_sources,
  include_directories: shaula_compositor_include,
  dependencies: [glib_dep, json_glib_dep, wayland_client_dep, shaula_runtime_dep],
)

shaula_compositor_runtime_dep = declare_dependency(
  link_with: shaula_compositor_runtime_c,
  include_directories: shaula_compositor_include,
  dependencies: [glib_dep, json_glib_dep, wayland_client_dep, shaula_runtime_dep],
)

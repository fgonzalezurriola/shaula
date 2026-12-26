# Blood compiles and links the programs. Meson decides where the files go and
# runs the contract scripts.
project(
  'shaula',
  version: '0.1.13',
  meson_version: '>=1.3.0',
)

fs = import('fs')
source_root = meson.project_source_root()
build_root = meson.project_build_root()
env_program = find_program('env')
blood = find_program('blood', dirs: fs.expanduser('~/.blood/bin'))
blood_flags = ['--dev']
blood_env = []
if get_option('buildtype') == 'release'
  # Without full LTO, reading a PNG takes twice as long.
  blood_flags = ['--release', '--lto=full']
  # Blood targets recent processors unless told otherwise. A release has to
  # start on every x86-64 and AArch64 machine.
  blood_env = ['BLOOD_CPU=' + (build_machine.cpu_family() == 'x86_64' ? 'x86-64' : 'generic')]
endif

# The programs find each other as neighbours, both here and once installed.
# `release-manifest.txt` lists the same names.
programs = {
  'shaula': 'shaula.cli.main',
  'shaula-overlay': 'shaula.overlay.main',
  'shaula-preview': 'shaula.preview.main',
  'shaula-settings': 'shaula.settings.main',
  'shaula-launcher': 'shaula.launcher.main',
  'shaula-shortcut-provider': 'shaula.provider.main',
  'shaula-portal-screenshot': 'shaula.screenshot.main',
}
# Only the contract scripts run it, in place of grim and the portal.
qa_programs = {'shaula-fake-capture': 'shaula.fake.main'}

# Blood keeps its own record of what changed, so every build asks it again. A
# build with nothing to do takes a tenth of a second.
#
# The programs build in parallel, but they cannot create that record together:
# all but one would fail with "source was superseded by a newer owner".
checked = custom_target(
  'check',
  output: 'check.txt',
  command: [env_program, '-C', source_root, blood, 'check'],
  capture: true,
  build_always_stale: true,
)
foreach name, entry : programs + qa_programs
  custom_target(
    name,
    output: name,
    command: [
      env_program, '-C', source_root, blood_env,
      blood, 'build', blood_flags, entry, '-o', build_root / name,
    ],
    depends: checked,
    build_by_default: true,
    build_always_stale: true,
    install: name in programs,
    install_dir: get_option('bindir'),
    install_mode: 'rwxr-xr-x',
  )
endforeach

datadir = get_option('datadir')
install_data('data/shaula.desktop', install_dir: datadir / 'applications')
install_data('data/release-manifest.txt', install_dir: datadir / 'shaula')

rsvg_convert = find_program('rsvg-convert')
shaula_app_icon = files('src/preview/icons/hicolor/scalable/apps/shaula.svg')
foreach icon_size : ['48', '64', '128', '256', '512']
  shaula_icon_size = icon_size
  subdir('src/preview/icons/hicolor/' + icon_size + 'x' + icon_size + '/apps')
endforeach
foreach kind : ['apps', 'actions']
  install_subdir(
    'src/preview/icons/hicolor/scalable' / kind,
    install_dir: datadir / 'icons' / 'hicolor' / 'scalable',
  )
endforeach
foreach version : ['noctalia', 'noctalia-v5']
  install_subdir(
    'integrations' / version / 'shaula',
    install_dir: datadir / 'shaula' / 'integrations' / version,
  )
endforeach

test('blood', blood, args: ['test'], workdir: source_root, suite: ['unit'], timeout: 300)
subdir('scripts/qa')

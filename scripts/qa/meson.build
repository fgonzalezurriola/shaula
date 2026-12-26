bash = find_program('bash')

test(
  'command-compatibility',
  bash,
  args: [
    files('assert-command-compatibility.sh'),
    build_root / 'shaula',
    build_root / 'shaula-fake-capture',
  ],
  depends: [built['shaula'], built['shaula-fake-capture']],
  suite: ['contract'],
  timeout: 60,
)
test(
  'install-contract',
  bash,
  args: [files('assert-install-contract.sh'), source_root, build_root],
  suite: ['contract'],
  timeout: 120,
)
test(
  'release-contract',
  bash,
  args: [files('assert-release-contract.sh'), source_root],
  suite: ['contract'],
  timeout: 30,
)

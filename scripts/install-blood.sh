#!/usr/bin/env bash
# Unpacks the Blood toolchain that workspace.blood asks for into PREFIX (by
# default /opt/blood), for CI and release containers. The hashes are pinned
# here so a replaced download stops the build.
# Usage: scripts/install-blood.sh [PREFIX]
set -euo pipefail

prefix="${1:-/opt/blood}"
version="0.0.22"
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

grep -Fq "toolchain: \"${version}\"" "${root}/workspace.blood" || {
  echo "scripts/install-blood.sh pins Blood ${version}, workspace.blood does not" >&2
  exit 1
}

case "$(uname -m)" in
  x86_64)
    arch="x86_64"
    sha256="f2189452575967f00d754e8a9c67dc6a915f9d8e8110b65514dcf52547e20b7b"
    ;;
  aarch64)
    arch="arm64"
    sha256="2a40114ff137097ea3910351f8859762712af567d5d4387ccf92ed15071da468"
    ;;
  *)
    echo "Blood has no Linux toolchain for $(uname -m)" >&2
    exit 1
    ;;
esac

archive="$(mktemp)"
trap 'rm -f "${archive}"' EXIT
curl -fsSL -o "${archive}" \
  "https://github.com/anomalyco/blood/releases/download/v${version}/blood-${version}-linux-${arch}.tar.gz"
echo "${sha256}  ${archive}" | sha256sum -c --quiet -
mkdir -p "${prefix}"
tar -xzf "${archive}" -C "${prefix}"
echo "${prefix}/blood"

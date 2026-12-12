#!/bin/sh
# Install actionlint, the GitHub Actions workflow checker, into a directory.
#
# Single source of truth for the actionlint version: used by the dev container
# (.devcontainer/Dockerfile) and by CI (.github/workflows/ci.yml).
# To update: change ACTIONLINT_VERSION and ACTIONLINT_SHA256 together; the
# checksum is listed in actionlint_<version>_checksums.txt of the release.
#
# Usage: scripts/install-actionlint.sh <install-dir>
set -eu

ACTIONLINT_VERSION="1.7.12"
ACTIONLINT_SHA256="8aca8db96f1b94770f1b0d72b6dddcb1ebb8123cb3712530b08cc387b349a3d8"

install_dir="${1:?usage: $0 <install-dir>}"
archive="actionlint_${ACTIONLINT_VERSION}_linux_amd64.tar.gz"
tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT

curl -fsSL -o "$tmp_dir/$archive" \
    "https://github.com/rhysd/actionlint/releases/download/v${ACTIONLINT_VERSION}/${archive}"
echo "${ACTIONLINT_SHA256}  $tmp_dir/$archive" | sha256sum -c -
tar -xzf "$tmp_dir/$archive" -C "$tmp_dir" actionlint
install -m 0755 "$tmp_dir/actionlint" "$install_dir/actionlint"
"$install_dir/actionlint" -version | head -n 1

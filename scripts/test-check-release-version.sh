#!/bin/sh
# Tests for scripts/check-release-version.sh. Plain POSIX sh, no test framework.
# CI runs it on every run, so the release-only checks are exercised on PRs too.
#
# Usage: scripts/test-check-release-version.sh
# Exit status: 0 if every case passes, 1 otherwise.
set -u

script_dir="$(cd "$(dirname "$0")" && pwd)"
check="$script_dir/check-release-version.sh"
tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT

failures=0
cases=0

# expect <pass|fail> <description> <args...>
expect()
{
    expected="$1"
    description="$2"
    shift 2
    cases=$((cases + 1))
    if sh "$check" "$@" >"$tmp_dir/out" 2>&1; then
        actual=pass
    else
        actual=fail
    fi
    if [ "$actual" != "$expected" ]; then
        failures=$((failures + 1))
        echo "FAIL: $description (expected $expected, got $actual)"
        sed 's/^/    /' "$tmp_dir/out"
    fi
}

# expect_message <text> <description> <args...>: the check fails and its output
# contains <text>. Pins the messages that tell the owner what went wrong.
expect_message()
{
    text="$1"
    description="$2"
    shift 2
    cases=$((cases + 1))
    if sh "$check" "$@" >"$tmp_dir/out" 2>&1; then
        failures=$((failures + 1))
        echo "FAIL: $description (expected fail, got pass)"
    elif ! grep -qF -- "$text" "$tmp_dir/out"; then
        failures=$((failures + 1))
        echo "FAIL: $description (output lacks '$text')"
        sed 's/^/    /' "$tmp_dir/out"
    fi
}

# --- format release: plain MAJOR.MINOR.PATCH, same rule as ReleaseVersion::parse
expect pass "release 0.3.1" format release "0.3.1"
expect pass "release 0.0.0" format release "0.0.0"
expect pass "release 10.20.30" format release "10.20.30"
expect pass "release with uint32 max part" format release "4294967295.0.0"
expect fail "release empty (no eligible commits)" format release ""
expect fail "release v prefix" format release "v0.3.1"
expect fail "release two parts" format release "0.3"
expect fail "release four parts" format release "0.3.1.2"
expect fail "release leading zero" format release "01.2.3"
expect fail "release leading zero in patch" format release "1.2.03"
expect fail "release pre-release" format release "0.3.1-dev.5"
expect fail "release build metadata" format release "0.3.1+abc"
expect fail "release trailing space" format release "0.3.1 "
expect fail "release trailing newline" format release "0.3.1
"
expect fail "release empty part" format release "0..1"
expect fail "release part above uint32" format release "4294967296.0.0"
expect fail "release 11-digit part" format release "10000000000.0.0"
# Three parts of at most 10 digits make at most 32 characters, the firmware's
# length limit, so the longest valid version sits exactly on that boundary.
expect pass "release of exactly 32 characters" format release "4294967295.4294967295.4294967295"
expect fail "release dev build (CI preview form)" format release "0.3.0-1a1c5e7-dev.141"

# --- format dev: X.Y.Z-<sha7>-dev.<run_number>, as CI builds it outside main
expect pass "dev CI preview form" format dev "0.3.0-1a1c5e7-dev.141"
expect pass "dev run number 1" format dev "1.0.0-abcdef0-dev.1"
expect fail "dev empty" format dev ""
expect fail "dev without base version (no eligible commits)" format dev "-dev.141"
expect fail "dev without sha (old documented form)" format dev "0.3.0-dev.141"
expect fail "dev without run number" format dev "0.3.0-1a1c5e7"
expect fail "dev short sha" format dev "0.3.0-1a1c5e-dev.141"
expect fail "dev uppercase sha" format dev "0.3.0-1A1C5E7-dev.141"
expect fail "dev leading zero in base" format dev "0.03.0-1a1c5e7-dev.141"
expect fail "dev plain release" format dev "0.3.0"
expect fail "unknown format kind" format nightly "0.3.0"

# --- tag-unused: v<version> must not exist yet (run inside a scratch repository)
repo="$tmp_dir/repo"
git init -q "$repo"
git -C "$repo" -c user.name=t -c user.email=t@example.invalid commit -q --allow-empty -m init
git -C "$repo" tag v0.3.0
expect pass "tag v0.3.1 unused" tag-unused "0.3.1" "$repo"
expect fail "tag v0.3.0 already exists" tag-unused "0.3.0" "$repo"

# --- in-binary: the version is a NUL-terminated string in firmware.bin
printf 'head\0000.3.1\000tail' >"$tmp_dir/fw-ok.bin"
printf 'head\00010.3.1\000tail' >"$tmp_dir/fw-longer.bin"
printf 'head\0000.3.0\000tail' >"$tmp_dir/fw-other.bin"
expect pass "binary contains version" in-binary "0.3.1" "$tmp_dir/fw-ok.bin"
expect fail "binary contains only a longer string" in-binary "0.3.1" "$tmp_dir/fw-longer.bin"
expect fail "binary contains another version" in-binary "0.3.1" "$tmp_dir/fw-other.bin"
expect fail "binary missing" in-binary "0.3.1" "$tmp_dir/missing.bin"
expect fail "binary check with empty version" in-binary "" "$tmp_dir/fw-ok.bin"

# --- release-files: version.txt and tag must match the firmware version
printf '0.3.1\n' >"$tmp_dir/version-ok.txt"
printf '0.3.2\n' >"$tmp_dir/version-higher.txt"
printf '0.3.0\n' >"$tmp_dir/version-lower.txt"
printf '\n' >"$tmp_dir/version-empty.txt"
printf '0.3.1' >"$tmp_dir/version-no-newline.txt"
printf '0.3.1\n\n' >"$tmp_dir/version-extra-line.txt"
expect pass "release files match" release-files "0.3.1" "$tmp_dir/version-ok.txt" "v0.3.1"
expect fail "version.txt higher (reinstall loop)" release-files "0.3.1" "$tmp_dir/version-higher.txt" "v0.3.1"
expect fail "version.txt lower" release-files "0.3.1" "$tmp_dir/version-lower.txt" "v0.3.1"
expect fail "version.txt empty" release-files "0.3.1" "$tmp_dir/version-empty.txt" "v0.3.1"
expect fail "version.txt without newline" release-files "0.3.1" "$tmp_dir/version-no-newline.txt" "v0.3.1"
expect fail "version.txt with extra line" release-files "0.3.1" "$tmp_dir/version-extra-line.txt" "v0.3.1"
expect fail "version.txt missing" release-files "0.3.1" "$tmp_dir/missing.txt" "v0.3.1"
expect fail "tag without v prefix" release-files "0.3.1" "$tmp_dir/version-ok.txt" "0.3.1"
expect fail "tag of another version" release-files "0.3.1" "$tmp_dir/version-ok.txt" "v0.3.2"
expect fail "tag empty (no action output)" release-files "0.3.1" "$tmp_dir/version-ok.txt" ""

# --- messages: an empty version (the tag action found no eligible commits)
#     must say so, not just report a malformed version
expect_message "nothing to release" "empty release version explains why" format release ""
expect_message "nothing to release" "empty dev version explains why" format dev ""

# --- usage errors
expect fail "no arguments"
expect fail "unknown mode" frobnicate "0.3.1"
expect fail "format without version" format release

if [ "$failures" -ne 0 ]; then
    echo "$failures of $cases cases failed"
    exit 1
fi
echo "All $cases cases passed"

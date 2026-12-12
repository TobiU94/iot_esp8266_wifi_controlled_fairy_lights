#!/bin/sh
# Release version checks for CI. They keep the version baked into
# firmware.bin, the git tag and version.txt consistent, so a release can never
# make lamps reinstall the same firmware at every OTA check.
# See .specify/bugs/release-version-mismatch/assessment.md.
#
# Usage:
#   check-release-version.sh format release <version>
#       <version> is a plain MAJOR.MINOR.PATCH, the rule the firmware applies
#       to version.txt (lib/OtaUpdater/ReleaseVersion.cpp): no leading zeros,
#       each part <= 4294967295, at most 32 characters.
#   check-release-version.sh format dev <version>
#       <version> is MAJOR.MINOR.PATCH-<sha7>-dev.<run_number>, the form CI
#       builds outside main.
#   check-release-version.sh tag-unused <version> [<repo-dir>]
#       The tag v<version> does not exist yet.
#   check-release-version.sh in-binary <version> <firmware.bin>
#       firmware.bin contains <version> as a NUL-terminated string.
#   check-release-version.sh release-files <version> <version.txt> <tag>
#       version.txt is exactly "<version>\n" and <tag> is v<version>.
#
# Exit status: 0 if the check passes, 1 if it fails, 2 on a usage error.
set -eu

MAX_LENGTH=32
UINT32_MAX=4294967295

fail()
{
    echo "check-release-version: $*" >&2
    exit 1
}

usage()
{
    sed -n '/^# Usage:/,/^# Exit status/p' "$0" | sed 's/^# \{0,1\}//' >&2
    exit 2
}

# Fails unless $1 is a plain release version MAJOR.MINOR.PATCH.
# POSIX sh has no local variables: use names no caller uses.
check_release_core()
{
    core_text="$1"
    case "$core_text" in
        *[!0-9.]* | .* | *. | *..*)
            return 1
            ;;
    esac
    old_ifs="$IFS"
    IFS=.
    # shellcheck disable=SC2086 # split on dots on purpose
    set -- $core_text
    IFS="$old_ifs"
    [ "$#" -eq 3 ] || return 1
    for part in "$@"; do
        case "$part" in
            0) ;;
            0*) return 1 ;; # leading zero
        esac
        [ "${#part}" -le 10 ] || return 1
        [ "$part" -le "$UINT32_MAX" ] || return 1
    done
}

check_format()
{
    kind="$1"
    version="$2"
    if [ -z "$version" ]; then
        fail "the version is empty. The tag action calculates no version when there" \
            "are no eligible commits since the last tag (for example a re-run after" \
            "the tag was pushed), so there is nothing to release. See" \
            "CONTRIBUTING.md, \"Recovering a failed release\"."
    fi
    case "$kind" in
        release)
            if [ "${#version}" -gt "$MAX_LENGTH" ] || ! check_release_core "$version"; then
                fail "release version '$version' is not a plain MAJOR.MINOR.PATCH" \
                    "(no prefix, no pre-release, no leading zeros, at most $MAX_LENGTH" \
                    "characters). Lamps would treat it as invalid."
            fi
            ;;
        dev)
            core="${version%%-*}"
            suffix="${version#"$core"}"
            check_release_core "$core" ||
                fail "dev version '$version' has no valid MAJOR.MINOR.PATCH base"
            echo "$suffix" | grep -Eqx -- '-[0-9a-f]{7}-dev\.[1-9][0-9]*' ||
                fail "dev version '$version' does not end in -<sha7>-dev.<run_number>"
            ;;
        *)
            echo "check-release-version: unknown format kind '$kind'" >&2
            usage
            ;;
    esac
    echo "OK: $kind version $version"
}

check_tag_unused()
{
    version="$1"
    repo="$2"
    [ -n "$version" ] || fail "the version is empty"
    if git -C "$repo" rev-parse -q --verify "refs/tags/v$version" >/dev/null; then
        fail "the tag v$version already exists. Releasing again would attach this" \
            "build to an existing tag. See CONTRIBUTING.md, \"Recovering a failed release\"."
    fi
    echo "OK: tag v$version is unused"
}

check_in_binary()
{
    version="$1"
    binary="$2"
    [ -n "$version" ] || fail "the version is empty"
    [ -f "$binary" ] || fail "firmware image '$binary' not found"
    # Split the image at NUL bytes and look for the version as a whole string,
    # so 0.3.1 does not match inside 10.3.1.
    tr '\000' '\n' <"$binary" | LC_ALL=C grep -aqxF -- "$version" ||
        fail "firmware image '$binary' does not contain the version string '$version'"
    echo "OK: $binary contains version $version"
}

check_release_files()
{
    version="$1"
    version_file="$2"
    tag="$3"
    [ -n "$version" ] || fail "the version is empty"
    [ -f "$version_file" ] || fail "'$version_file' not found"
    printf '%s\n' "$version" | cmp -s - "$version_file" ||
        fail "'$version_file' does not contain exactly '$version' (found:" \
            "'$(head -c 64 "$version_file")'). Lamps would see a different version" \
            "than the firmware reports."
    [ "$tag" = "v$version" ] ||
        fail "the tag '$tag' is not 'v$version'"
    echo "OK: $version_file and tag $tag match version $version"
}

[ "$#" -ge 1 ] || usage
mode="$1"
shift
case "$mode" in
    format)
        [ "$#" -eq 2 ] || usage
        check_format "$1" "$2"
        ;;
    tag-unused)
        [ "$#" -eq 1 ] || [ "$#" -eq 2 ] || usage
        check_tag_unused "$1" "${2:-.}"
        ;;
    in-binary)
        [ "$#" -eq 2 ] || usage
        check_in_binary "$1" "$2"
        ;;
    release-files)
        [ "$#" -eq 3 ] || usage
        check_release_files "$1" "$2" "$3"
        ;;
    *)
        echo "check-release-version: unknown mode '$mode'" >&2
        usage
        ;;
esac

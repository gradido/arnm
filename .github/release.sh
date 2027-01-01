#!/usr/bin/env bash
# Turns the "Unreleased" section of CHANGELOG.md into the next version.
#
#   .github/release.sh --check         only verify the heading
#   .github/release.sh TITLE NOTES     edit the files, write the section to NOTES, print the version
#
# The heading decides which number moves:
#
#   ## Unreleased             patch
#   ## Unreleased -- minor
#   ## Unreleased -- major
#
# Without such a section it is a patch, and TITLE becomes its only entry.
# Works on the current directory, which is what lets release_test.sh run it on a copy.
set -euo pipefail

fail() { echo "release: $*" >&2; exit 1; }

headings=$(grep -iE '^#+ *\[?unreleased' CHANGELOG.md || true)
level=patch
if [ -n "$headings" ]; then
  case "$headings" in
    "## Unreleased") ;;
    "## Unreleased -- minor") level=minor ;;
    "## Unreleased -- major") level=major ;;
    *) fail "expected one '## Unreleased', optionally with ' -- minor' or ' -- major', got: $headings" ;;
  esac
  [ "$(grep -m1 '^## ' CHANGELOG.md)" = "$headings" ] ||
    fail "'$headings' has to stand above every released version"
  awk '/^## /{n++; next} n==1 && /[^[:space:]]/{found=1} END{exit !found}' CHANGELOG.md ||
    fail "'$headings' has no entries"
fi
[ "${1-}" = --check ] && exit 0
[ $# -eq 2 ] || fail "usage: release.sh --check | release.sh TITLE NOTES"

current=$(sed -nE 's/^ *\.version = "([0-9]+\.[0-9]+\.[0-9]+)",$/\1/p' build.zig.zon)
[ -n "$current" ] || fail "no version in build.zig.zon"
IFS=. read -r major minor patch <<<"$current"
case "$level" in
  major) version=$((major + 1)).0.0 ;;
  minor) version=$major.$((minor + 1)).0 ;;
  patch) version=$major.$minor.$((patch + 1)) ;;
esac

# Replaces the one match of a pattern, and fails if there is not exactly one.
replace() {
  TEXT="$3" perl -0pi -e '$n = s/'"$2"'/$ENV{TEXT}/gm; END { exit($n != 1) }' "$1" ||
    fail "$1: expected exactly one match for $2"
}
replace build.zig.zon '(?<=\.version = ")[0-9.]+(?=")' "$version"
replace Doxyfile '(?<=^PROJECT_NUMBER         = )[0-9.]+$' "$version"
replace README.md '(?<=gradido\/arnm#v)[0-9.]+' "$version"

heading="## $version -- $(date -u +%F)"
if [ -n "$headings" ]; then
  replace CHANGELOG.md '^## Unreleased.*$' "$heading"
else
  replace CHANGELOG.md '\A(?s:.*?)\K(?=^## )' "$heading"$'\n\n'"- $1"$'\n\n'
fi
awk '/^## /{n++; next} n==1' CHANGELOG.md | sed '1{/^$/d;}' >"$2"
echo "$version"

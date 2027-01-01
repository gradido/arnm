#!/usr/bin/env bash
# Runs release.sh on copies of the files it edits.
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
cd "$dir"

# setup SECTION: version 1.2.3, with SECTION above the released ones
setup() {
  cp "$root"/{build.zig.zon,Doxyfile,README.md} .
  sed -i 's/^\( *\.version = \)".*",$/\1"1.2.3",/' build.zig.zon
  printf '# Changelog\n\nIntro.\n\n%b## 1.2.3 -- 2020-01-01\n\nOld.\n' "$1" >CHANGELOG.md
}
# expect VERSION SECTION NOTES
expect() {
  setup "$2"
  got=$("$root/.github/release.sh" 'PR $title / "x" & `y`' notes)
  [ "$got" = "$1" ] || { echo "expected $1, got $got for: $2" >&2; exit 1; }
  grep -qF ".version = \"$1\"," build.zig.zon
  grep -qxF "PROJECT_NUMBER         = $1" Doxyfile
  grep -qF "gradido/arnm#v$1" README.md
  [ "$(grep '^## ' CHANGELOG.md)" = "## $1 -- $(date -u +%F)"$'\n''## 1.2.3 -- 2020-01-01' ]
  [ "$(cat notes)" = "$3" ]
}
refuse() {
  setup "$1"
  ! "$root/.github/release.sh" --check 2>/dev/null || { echo "accepted: $1" >&2; exit 1; }
}

expect 1.2.4 '## Unreleased\n\nNew.\n\n' 'New.'
expect 1.3.0 '## Unreleased -- minor\n\nNew.\n\n' 'New.'
expect 2.0.0 '## Unreleased -- major\n\nNew.\n\n' 'New.'
expect 1.2.4 '' '- PR $title / "x" & `y`'
refuse '## Unreleased -- mayor\n\nNew.\n\n'
refuse '## Unreleased\n\n'
refuse '## Unreleased\n\nNew.\n\n## Unreleased -- minor\n\nNew.\n\n'
refuse '## 1.2.4 -- 2020-01-02\n\nNew.\n\n## Unreleased\n\nNew.\n\n'
echo "release.sh ok"

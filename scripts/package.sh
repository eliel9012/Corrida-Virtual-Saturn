#!/usr/bin/env bash
set -euo pipefail

project_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
archive="$project_dir/build/Corrida-Virtual-Saturn.zip"

command -v zip >/dev/null 2>&1 || {
  printf 'Erro: zip ausente.\n' >&2
  exit 127
}
command -v unzip >/dev/null 2>&1 || {
  printf 'Erro: unzip ausente.\n' >&2
  exit 127
}

"$project_dir/scripts/check.sh"
mkdir -p "$project_dir/build"
staging_root="$(mktemp -d "$project_dir/build/package.XXXXXX")"
trap 'rm -rf "$staging_root"' EXIT
package_dir="$staging_root/Corrida-Virtual-Saturn"
mkdir -p "$package_dir"

cp "$project_dir/saturn/corrida-virtual-saturn.cue" "$package_dir/"
cp "$project_dir/saturn/corrida-virtual-saturn.iso" "$package_dir/"
cp "$project_dir/saturn/02-race.raw" "$package_dir/"
cp "$project_dir/README.md" "$package_dir/"

archive_tmp="$staging_root/Corrida-Virtual-Saturn.zip"
(
  cd "$staging_root"
  zip -q -X -r "$archive_tmp" Corrida-Virtual-Saturn
)
mv -f "$archive_tmp" "$archive"
unzip -tqq "$archive"
printf '%s\n' "$archive"

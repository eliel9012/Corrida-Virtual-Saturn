#!/usr/bin/env bash
set -euo pipefail

project_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
saturn_dir="$project_dir/saturn"
audio_header="$saturn_dir/generated/audio.h"
image='ijacquez/yaul@sha256:b6d272204767cd0a734139dd3a2ab298ef5912fb7b7224b78e6d9fac1a7825a6'

die() {
  printf 'Erro: %s\n' "$*" >&2
  exit 1
}

command -v node >/dev/null 2>&1 || die 'node ausente.'
command -v docker >/dev/null 2>&1 || die 'docker ausente.'
docker info >/dev/null 2>&1 || die 'Docker daemon indisponível.'

cd "$project_dir"
node tools/export_tracks.mjs
node tools/generate_audio.mjs

mkdir -p "$saturn_dir/generated"
if [[ ! -s "$audio_header" ]]; then
  printf '%s\n' \
    '/* Bootstrap; tools/finalize_audio.mjs replaces this file. */' \
    '#ifndef CORRIDA_GENERATED_AUDIO_H' \
    '#define CORRIDA_GENERATED_AUDIO_H' \
    '#define RACE_AUDIO_START_FAD 0' \
    '#define RACE_AUDIO_SECTORS 0' \
    '#define RACE_AUDIO_FRAMES 0' \
    '#endif' > "$audio_header"
fi

docker_make() {
  docker run --rm --platform linux/amd64 \
    -v "$project_dir:/work" \
    -w /work/saturn \
    "$image" make
}

build_pass() {
  local pass="$1"
  printf 'Build Saturn: passe %s/3\n' "$pass"
  rm -f "$saturn_dir/corrida-virtual-saturn.cue"
  docker_make
}

build_pass 1
node tools/finalize_audio.mjs

build_pass 2
node tools/finalize_audio.mjs

stable_header="$(mktemp "${TMPDIR:-/tmp}/corrida-audio.XXXXXX")"
trap 'rm -f "$stable_header"' EXIT
cp "$audio_header" "$stable_header"

build_pass 3
node tools/finalize_audio.mjs
cmp -s "$stable_header" "$audio_header" || \
  die 'layout CD não convergiu em três passes.'

node tools/fix_cue.mjs
printf 'Build Saturn concluído: CUE plano, ISO e CDDA.\n'

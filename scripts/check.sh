#!/usr/bin/env bash
set -euo pipefail

project_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
saturn_dir="$project_dir/saturn"
tracks="$saturn_dir/generated/tracks.h"
audio_header="$saturn_dir/generated/audio.h"
elf="$saturn_dir/build/corrida-virtual-saturn.elf"
cue="$saturn_dir/corrida-virtual-saturn.cue"
iso="$saturn_dir/corrida-virtual-saturn.iso"
source_audio="$saturn_dir/audio-tracks/02-race.raw"
flat_audio="$saturn_dir/02-race.raw"
logo_texture="$saturn_dir/assets/LOGO.TEX"

die() {
  printf 'Erro de validação: %s\n' "$*" >&2
  exit 1
}

require_file() {
  [[ -s "$1" ]] || die "arquivo ausente/vazio: $1"
}

require_file "$tracks"
require_file "$audio_header"
require_file "$elf"
require_file "$cue"
require_file "$iso"
require_file "$source_audio"
require_file "$flat_audio"
require_file "$logo_texture"

grep -Eq '^#define TRACK_COUNT 3$' "$tracks" || die 'TRACK_COUNT diferente de 3.'
grep -Eq '^#define CAR_COUNT 4$' "$tracks" || die 'CAR_COUNT diferente de 4.'
cmp -s "$source_audio" "$flat_audio" || die 'áudio plano difere do áudio gerado.'

iso_size="$(wc -c < "$iso" | tr -d '[:space:]')"
audio_size="$(wc -c < "$flat_audio" | tr -d '[:space:]')"
logo_size="$(wc -c < "$logo_texture" | tr -d '[:space:]')"
(( iso_size >= 34816 && iso_size % 2048 == 0 )) || die 'ISO inválida ou desalinhada.'
(( audio_size >= 352800 && audio_size % 2352 == 0 )) || die 'CDDA inválido ou desalinhado.'
(( logo_size == 320 * 224 * 2 )) || die 'textura da logo não é RGB1555 320x224.'

iso_magic="$(dd if="$iso" bs=1 skip=32769 count=5 2>/dev/null)"
[[ "$iso_magic" == 'CD001' ]] || die 'assinatura ISO9660 ausente.'
elf_magic="$(od -An -tx1 -N4 "$elf" | tr -d '[:space:]')"
[[ "$elf_magic" == '7f454c46' ]] || die 'ELF SuperH inválido.'
elf_machine="$(od -An -tx1 -j18 -N2 "$elf" | tr -d '[:space:]')"
[[ "$elf_machine" == '002a' ]] || die 'ELF não usa arquitetura SuperH.'

grep -Fqx 'FILE "corrida-virtual-saturn.iso" BINARY' "$cue" || die 'CUE não referencia ISO local.'
grep -Fqx 'FILE "02-race.raw" BINARY' "$cue" || die 'CUE não referencia CDDA local.'
grep -Fqx '  TRACK 01 MODE1/2048' "$cue" || die 'faixa de dados ausente.'
grep -Fqx '  TRACK 02 AUDIO' "$cue" || die 'faixa CDDA ausente.'
grep -Fqx '    INDEX 01 00:02:00' "$cue" || die 'pregap CDDA incorreto.'
[[ "$(grep -c '^FILE ' "$cue")" -eq 2 ]] || die 'quantidade de arquivos no CUE inválida.'
if grep -Eq '^FILE "([^"/\\]*[/\\]|\.\.)' "$cue"; then
  die 'CUE contém caminho externo/inseguro.'
fi

iso_sectors=$((iso_size / 2048))
audio_sectors=$((audio_size / 2352))
expected_start_fad=$((150 + iso_sectors + 150))
expected_audio_sectors=$((audio_sectors - 150))
expected_audio_frames=$((expected_audio_sectors * 60 / 75))
actual_start_fad="$(awk '$2 == "RACE_AUDIO_START_FAD" { print $3 }' "$audio_header")"
actual_audio_sectors="$(awk '$2 == "RACE_AUDIO_SECTORS" { print $3 }' "$audio_header")"
actual_audio_frames="$(awk '$2 == "RACE_AUDIO_FRAMES" { print $3 }' "$audio_header")"

[[ "$actual_start_fad" == "$expected_start_fad" ]] || die 'RACE_AUDIO_START_FAD divergente.'
[[ "$actual_audio_sectors" == "$expected_audio_sectors" ]] || die 'RACE_AUDIO_SECTORS divergente.'
[[ "$actual_audio_frames" == "$expected_audio_frames" ]] || die 'RACE_AUDIO_FRAMES divergente.'

printf 'OK: dados, logo RGB1555, ELF, ISO9660, CUE plano e CDDA validados.\n'

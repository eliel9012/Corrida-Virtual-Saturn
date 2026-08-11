#!/usr/bin/env bash
set -euo pipefail

project_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
saturn_dir="$project_dir/saturn"
cue="$saturn_dir/corrida-virtual-saturn.cue"
iso="$saturn_dir/corrida-virtual-saturn.iso"
audio="$saturn_dir/02-race.raw"
audio_header="$saturn_dir/generated/audio.h"
bios_source_dir="${SATURN_BIOS_DIR:-$HOME/Downloads/Sega Saturn Bios (All Regions)}"
firmware_dir="$HOME/.mednafen/firmware"
smoke_seconds="${SMOKE_SECONDS:-8}"
require_emulator="${SMOKE_REQUIRE_EMULATOR:-0}"
expected_sgid="${SMOKE_EXPECTED_SGID:-T-99901G}"
log_dir="${SMOKE_LOG_DIR:-$project_dir/build/smoke-test}"
mednafen_log="$log_dir/mednafen.log"

na_eu_hash='96e106f740ab448cf89f0dd49dfbac7fe5391cb6bd6e14ad5e3061c13330266f'
jp_hash='dcfef4b99605f872b6c3b6d05c045385cdea3d1b702906a0ed930df7bcb7deac'
na_eu_bios=''
jp_bios=''
runtime_dir=''
emu_pid=''

die() {
  printf 'Erro no smoke test: %s\n' "$*" >&2
  exit 1
}

hash_file() {
  if command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "$1" | awk '{ print $1 }'
  elif command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | awk '{ print $1 }'
  else
    die 'shasum/sha256sum ausente.'
  fi
}

stop_emulator() {
  local attempt
  if [[ -z "$emu_pid" ]] || ! kill -0 "$emu_pid" 2>/dev/null; then
    return
  fi

  kill -TERM "$emu_pid" 2>/dev/null || true
  for attempt in {1..20}; do
    if ! kill -0 "$emu_pid" 2>/dev/null; then
      wait "$emu_pid" 2>/dev/null || true
      emu_pid=''
      return
    fi
    sleep 0.1
  done

  kill -KILL "$emu_pid" 2>/dev/null || true
  wait "$emu_pid" 2>/dev/null || true
  emu_pid=''
}

cleanup() {
  stop_emulator
  if [[ -n "$runtime_dir" && -d "$runtime_dir" ]]; then
    rm -rf "$runtime_dir"
  fi
}
trap cleanup EXIT INT TERM

[[ "$smoke_seconds" =~ ^[0-9]+$ ]] || die 'SMOKE_SECONDS precisa ser inteiro.'
(( smoke_seconds >= 1 && smoke_seconds <= 120 )) || die 'SMOKE_SECONDS precisa ficar entre 1 e 120.'
[[ "$require_emulator" == '0' || "$require_emulator" == '1' ]] || die 'SMOKE_REQUIRE_EMULATOR aceita 0 ou 1.'

printf '1/5 Build e validação estrutural...\n'
(cd "$project_dir" && make check)

printf '2/5 SGID, faixas e áudio...\n'
[[ -s "$cue" && -s "$iso" && -s "$audio" && -s "$audio_header" ]] || die 'imagem ou áudio ausente.'
actual_sgid="$(dd if="$iso" bs=1 skip=32 count=10 2>/dev/null | sed 's/[[:space:]]*$//')"
[[ "$actual_sgid" == "$expected_sgid" ]] || die "SGID '$actual_sgid'; esperado '$expected_sgid'."
[[ "$(grep -Ec '^[[:space:]]+TRACK [0-9]{2} ' "$cue")" -eq 2 ]] || die 'CUE precisa ter exatamente 2 faixas.'
grep -Eq '^[[:space:]]+TRACK 01 MODE1/2048$' "$cue" || die 'faixa 01 de dados ausente.'
grep -Eq '^[[:space:]]+TRACK 02 AUDIO$' "$cue" || die 'faixa 02 CDDA ausente.'
grep -Fqx 'FILE "corrida-virtual-saturn.iso" BINARY' "$cue" || die 'CUE não referencia ISO local.'
grep -Fqx 'FILE "02-race.raw" BINARY' "$cue" || die 'CUE não referencia áudio local.'
audio_start="$(awk '$2 == "RACE_AUDIO_START_FAD" { print $3 }' "$audio_header")"
audio_sectors="$(awk '$2 == "RACE_AUDIO_SECTORS" { print $3 }' "$audio_header")"
[[ "$audio_start" =~ ^[0-9]+$ && "$audio_sectors" =~ ^[0-9]+$ ]] || die 'metadados CDDA inválidos.'
(( audio_start > 150 && audio_sectors > 0 )) || die 'faixa CDDA vazia.'
printf 'OK: SGID=%s; 2 faixas; CDDA=%s setores.\n' "$actual_sgid" "$audio_sectors"

printf '3/5 Garantia: BIOS fora do repositório...\n'
while IFS= read -r -d '' candidate; do
  candidate_hash="$(hash_file "$candidate")"
  if [[ "$candidate_hash" == "$na_eu_hash" || "$candidate_hash" == "$jp_hash" ]]; then
    die "BIOS detectada dentro do projeto: $candidate"
  fi
done < <(find "$project_dir" -type f -size 524288c -print0)

printf '4/5 BIOS legal por SHA-256, somente leitura...\n'
for search_dir in "$bios_source_dir" "$firmware_dir"; do
  [[ -d "$search_dir" ]] || continue
  while IFS= read -r -d '' candidate; do
    candidate_hash="$(hash_file "$candidate")"
    if [[ -z "$na_eu_bios" && "$candidate_hash" == "$na_eu_hash" ]]; then
      na_eu_bios="$candidate"
    fi
    if [[ -z "$jp_bios" && "$candidate_hash" == "$jp_hash" ]]; then
      jp_bios="$candidate"
    fi
  done < <(find "$search_dir" -maxdepth 2 -type f -iname '*.bin' -print0)
done
[[ -n "$na_eu_bios" ]] || die 'BIOS EUA/Europa válida ausente. Defina SATURN_BIOS_DIR.'
printf 'OK: BIOS EUA/Europa válida.\n'
if [[ -n "$jp_bios" ]]; then
  printf 'OK: BIOS Japão v1.01 válida.\n'
else
  printf 'Aviso: BIOS Japão v1.01 não encontrada; boot NA/EU ainda testável.\n'
fi

printf '5/5 Boot Mednafen por %ss...\n' "$smoke_seconds"
if ! command -v mednafen >/dev/null 2>&1; then
  [[ "$require_emulator" == '0' ]] || die 'Mednafen ausente.'
  printf 'SKIP: Mednafen ausente. Build e imagem aprovados.\n'
  exit 0
fi
if [[ "$(uname -s)" != 'Darwin' && -z "${DISPLAY:-}" && -z "${WAYLAND_DISPLAY:-}" ]]; then
  [[ "$require_emulator" == '0' ]] || die 'sessão gráfica ausente para Mednafen.'
  printf 'SKIP: sessão gráfica ausente. Build e imagem aprovados.\n'
  exit 0
fi

mkdir -p "$log_dir"
: > "$mednafen_log"
runtime_dir="$(mktemp -d "${TMPDIR:-/tmp}/corrida-saturn-mednafen.XXXXXX")"
mkdir -p "$runtime_dir/firmware"
ln -s "$na_eu_bios" "$runtime_dir/firmware/mpr-17933.bin"
if [[ -n "$jp_bios" ]]; then
  ln -s "$jp_bios" "$runtime_dir/firmware/sega_101.bin"
fi

MEDNAFEN_HOME="$runtime_dir" mednafen -force_module ss "$cue" >"$mednafen_log" 2>&1 &
emu_pid=$!
for ((elapsed = 0; elapsed < smoke_seconds; elapsed++)); do
  sleep 1
  if ! kill -0 "$emu_pid" 2>/dev/null; then
    wait "$emu_pid" || status=$?
    emu_pid=''
    tail -n 30 "$mednafen_log" >&2 || true
    die "Mednafen encerrou antes do limite (status ${status:-0})."
  fi
done
stop_emulator

if grep -Eqi 'unrecognized BIOS|BIOS sanity check failed|assertion failed|segmentation fault|fatal error|unknown file format' "$mednafen_log"; then
  tail -n 30 "$mednafen_log" >&2 || true
  die 'Mednafen registrou erro.'
fi
grep -Fq 'Using module: ss(Sega Saturn)' "$mednafen_log" || die 'log não confirmou módulo Saturn.'
grep -Eq "SGID:[[:space:]]+$expected_sgid" "$mednafen_log" || die 'log não confirmou SGID.'
grep -Eq 'Last Track:[[:space:]]+2' "$mednafen_log" || die 'log não confirmou duas faixas.'
grep -Eq 'Track[[:space:]]+1,.*DATA' "$mednafen_log" || die 'log não confirmou faixa de dados.'
grep -Eq 'Track[[:space:]]+2,.*AUDIO' "$mednafen_log" || die 'log não confirmou faixa CDDA.'
printf 'OK: boot permaneceu ativo por %ss. Log: %s\n' "$smoke_seconds" "$mednafen_log"
printf 'SMOKE OK\n'

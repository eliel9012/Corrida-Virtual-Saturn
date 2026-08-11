#!/usr/bin/env bash
set -euo pipefail

project_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cue="$project_dir/saturn/corrida-virtual-saturn.cue"
firmware_dir="$HOME/.mednafen/firmware"
bios_source_dir="${SATURN_BIOS_DIR:-$HOME/Downloads/Sega Saturn Bios (All Regions)}"
na_eu_hash='96e106f740ab448cf89f0dd49dfbac7fe5391cb6bd6e14ad5e3061c13330266f'
jp_hash='dcfef4b99605f872b6c3b6d05c045385cdea3d1b702906a0ed930df7bcb7deac'

die() {
  printf 'Erro: %s\n' "$*" >&2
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

valid_bios() {
  [[ -f "$1" ]] && [[ "$(hash_file "$1")" == "$2" ]]
}

install_bios() {
  local expected_hash="$1"
  local destination="$2"
  shift 2

  if valid_bios "$destination" "$expected_hash"; then
    chmod 600 "$destination"
    return
  fi

  local candidate
  for candidate in "$@"; do
    if valid_bios "$candidate" "$expected_hash"; then
      mkdir -p "$firmware_dir"
      chmod 700 "$firmware_dir"
      install -m 600 "$candidate" "$destination"
      return
    fi
  done

  die "BIOS legal não encontrada para $(basename "$destination"). Use SATURN_BIOS_DIR."
}

command -v mednafen >/dev/null 2>&1 || die 'Mednafen ausente. Instale: brew install mednafen'

if [[ ! -s "$cue" ]]; then
  "$project_dir/scripts/build.sh"
fi
"$project_dir/scripts/check.sh"

install_bios "$na_eu_hash" "$firmware_dir/mpr-17933.bin" \
  "$bios_source_dir/Sega Saturn BIOS (USA).bin" \
  "$bios_source_dir/Sega Saturn BIOS (EUR).bin"
install_bios "$jp_hash" "$firmware_dir/sega_101.bin" \
  "$bios_source_dir/Sega Saturn BIOS v1.01 (JAP).bin"

printf 'Teclado: setas=direção, W=acelerar/C, S=frear/B, Espaço=drift/A, Shift=nitro/X, R=recuperar/Y, Enter=Start.\n'
exec mednafen \
  -force_module ss \
  -ss.input.port1 gamepad \
  -ss.input.port1.gamepad.up 'keyboard 0x0 82' \
  -ss.input.port1.gamepad.down 'keyboard 0x0 81' \
  -ss.input.port1.gamepad.left 'keyboard 0x0 80' \
  -ss.input.port1.gamepad.right 'keyboard 0x0 79' \
  -ss.input.port1.gamepad.a 'keyboard 0x0 44' \
  -ss.input.port1.gamepad.b 'keyboard 0x0 22' \
  -ss.input.port1.gamepad.c 'keyboard 0x0 26' \
  -ss.input.port1.gamepad.x 'keyboard 0x0 225' \
  -ss.input.port1.gamepad.y 'keyboard 0x0 21' \
  -ss.input.port1.gamepad.start 'keyboard 0x0 40' \
  "$cue"

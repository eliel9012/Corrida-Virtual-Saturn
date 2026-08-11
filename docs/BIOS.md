# BIOS do Sega Saturn

BIOS é necessária para executar a imagem no Mednafen. Não é necessária para compilar.

## Regra legal

Use somente dump obtido do seu próprio console, conforme legislação aplicável. Este projeto não baixa, copia, empacota ou publica BIOS. Nunca coloque BIOS dentro do repositório, release, artefato de CI ou ZIP do jogo.

A CI calcula SHA-256 de arquivos versionados e falha caso encontre uma das BIOS reconhecidas abaixo.

## Arquivos aceitos pelo Mednafen

Segundo a [documentação oficial do módulo Saturn](https://mednafen.github.io/documentation/ss.html#Section_firmware_bios):

| Região | Nome esperado | SHA-256 esperado |
| --- | --- | --- |
| Japão | `sega_101.bin` | `dcfef4b99605f872b6c3b6d05c045385cdea3d1b702906a0ed930df7bcb7deac` |
| EUA/Europa | `mpr-17933.bin` | `96e106f740ab448cf89f0dd49dfbac7fe5391cb6bd6e14ad5e3061c13330266f` |

Nomes e hashes são identificadores públicos; bytes da BIOS continuam protegidos e não fazem parte deste projeto.

## Instalação no macOS/Linux

Crie diretório privado de firmware:

```sh
mkdir -p "$HOME/.mednafen/firmware"
```

Copie somente dump compatível e renomeie na cópia. Exemplo EUA/Europa:

```sh
cp "/caminho/privado/Sega Saturn BIOS (USA).bin" \
  "$HOME/.mednafen/firmware/mpr-17933.bin"
chmod 600 "$HOME/.mednafen/firmware/mpr-17933.bin"
```

Exemplo Japão:

```sh
cp "/caminho/privado/Sega Saturn BIOS v1.01 (JAP).bin" \
  "$HOME/.mednafen/firmware/sega_101.bin"
chmod 600 "$HOME/.mednafen/firmware/sega_101.bin"
```

Confirme integridade:

```sh
shasum -a 256 "$HOME/.mednafen/firmware/mpr-17933.bin"
shasum -a 256 "$HOME/.mednafen/firmware/sega_101.bin"
```

No Linux, `sha256sum` pode substituir `shasum -a 256`.

Não copie Boot Disc (`.ccd`, `.img`, `.sub`). Esses arquivos não são BIOS e não são usados pelo fluxo de desenvolvimento.

## Executar

```sh
make run
```

Ou diretamente:

```sh
mednafen saturn/corrida-virtual-saturn.cue
```

Abra `.cue`, não `.iso`, para preservar faixa CDDA.

## Diagnóstico

`BIOS Saturn ausente`: confira diretório e nome exato.

`Unrecognized BIOS`: confira SHA-256; não desative `ss.bios_sanity`. Dump diferente, truncado ou corrompido precisa ser refeito no console de origem.

Tela sem música: provavelmente `.iso` foi aberta diretamente. Feche e abra `.cue`.

Região incorreta: instale ambos os dumps legais ou configure `ss.bios_jp`/`ss.bios_na_eu` no Mednafen. O IP do jogo declara regiões amplas; em hardware real, comportamento ainda precisa ser validado em cada região.

## Hardware real

BIOS não precisa acompanhar CUE/ISO. Use método homebrew autorizado pelo proprietário do console: ODE compatível, cartucho de desenvolvimento ou CD-R em console preparado legalmente. Preserve `corrida-virtual-saturn.cue`, `corrida-virtual-saturn.iso` e `02-race.raw` juntos no mesmo diretório.

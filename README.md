# Corrida Virtual Saturn

![Logo Corrida Virtual Saturn](assets/corrida-virtual-logo.png)

Jogo de corrida low-poly nativo para Sega Saturn, inspirado na linguagem visual dos arcades de 1994. O projeto usa C e [Yaul](https://github.com/yaul-org/libyaul); não depende de JavaScript ou Three.js no console.

Estado atual: protótipo jogável. Compila uma imagem de CD com três pistas, quatro carros, cinco rivais, morros, seleção de conteúdo, drift, nitro, vácuo, colisões, voltas e música CDDA.

A sequência de abertura exibe primeiro:

```text
@ Copyright
Eliel Felipe Junior 2026
```

Depois, apresenta a logo oficial acima e segue para tela inicial.

> Este repositório não contém BIOS, SDK proprietário da Sega nem conteúdo extraído de jogos comerciais.

## Requisitos

- Git
- GNU Make
- Node.js 20 ou posterior
- Docker com suporte à plataforma `linux/amd64`
- Mednafen 1.32.1 ou posterior para executar localmente
- Dump legal de BIOS do próprio Sega Saturn

O compilador SH-2 e o Yaul vêm da imagem imutável `ijacquez/yaul@sha256:b6d272204767cd0a734139dd3a2ab298ef5912fb7b7224b78e6d9fac1a7825a6`. Não é necessário instalar um cross-compiler global.

No macOS:

```sh
brew install node make mednafen colima docker
```

Instale também Docker Desktop ou Colima. Em Apple Silicon, o build usa emulação `linux/amd64`; a primeira execução pode demorar mais.

## Build

```sh
git clone https://github.com/eliel9012/Corrida-Virtual-Saturn.git
cd Corrida-Virtual-Saturn
make build
make check
```

Saídas principais:

- `saturn/corrida-virtual-saturn.cue`
- `saturn/corrida-virtual-saturn.iso`
- `saturn/02-race.raw`
- `saturn/build/corrida-virtual-saturn.elf`

Abra sempre o arquivo `.cue`. Ele descreve a faixa de dados e a faixa CDDA; abrir somente o `.iso` remove a música.

O build executa três passagens de link/ISO. Cada passagem recalcula o FAD e a duração da faixa de áudio, estabilizando os endereços gravados em `saturn/generated/audio.h`.

## Executar

Primeiro configure uma BIOS legal conforme [docs/BIOS.md](docs/BIOS.md). Depois:

```sh
make run
```

O comando abre `saturn/corrida-virtual-saturn.cue` no Mednafen. Para criar pacote distribuível sem BIOS:

```sh
make package
```

Saída: `build/Corrida-Virtual-Saturn.zip`.

## Controles

| Tela/corrida | Saturn | Mapeamento padrão Mednafen |
| --- | --- | --- |
| Navegar/direção | D-pad | Setas |
| Confirmar/acelerar | C | `W` |
| Voltar/frear | B | `S` |
| Drift | A + direção | Espaço + setas |
| Nitro | X + C | Shift + `W` |
| Recuperar para centro | Y | `R` |
| Iniciar/pausar | Start | Enter |

Todos os menus funcionam via controle digital. Mouse, clique e toque não são usados. Mapeamentos do Mednafen podem variar conforme a configuração local; pressione `Alt+Shift+1` para reconfigurar a porta 1.

## Conteúdo

- Carros: Falcon GT, Vortex R, Comet 16V e Phantom X.
- Pistas: Costa Sol, Serra Alta e Vale Rubro.
- Corrida: três voltas contra cinco rivais.
- Vídeo: 320×224, polígonos VDP1, fundo/texto VDP2, cores RGB1555 e sincronização por VBlank.
- Áudio: faixa PCM estéreo 44,1 kHz convertida em CDDA durante o build.
- Abertura: copyright autoral seguido por logo bitmap RGB1555 antes do título.

## Estrutura

```text
saturn/main.c                 jogo, física, IA, estados e render
saturn/Makefile               metadados do CD e regras Yaul
saturn/generated/             headers gerados; não editar manualmente
tools/source-data.json        fonte de carros, pistas e paletas
tools/export_tracks.mjs       amostragem Catmull-Rom e exportação C
tools/export_logo.mjs         conversão PNG para textura RGB1555
tools/generate_audio.mjs      geração determinística da faixa CDDA
tools/finalize_audio.mjs      cálculo de FAD/setores do áudio
tools/fix_cue.mjs             normalização do CUE para emuladores estritos
scripts/build.sh              build reproduzível completo
scripts/check.sh              validações de dados e artefatos
scripts/run.sh                inicialização no Mednafen
scripts/package.sh            pacote de distribuição
docs/ARCHITECTURE.md          arquitetura técnica
docs/BIOS.md                  configuração legal da BIOS
```

## Desenvolvimento

Edite `tools/source-data.json` para mudar carros, cores ou pontos de controle das pistas. Depois execute:

```sh
make assets
make build
make check
```

Não edite `saturn/generated/tracks.h` ou `saturn/generated/audio.h` diretamente. Mudanças no pipeline devem manter geração determinística e build limpo na CI.

Limitações atuais:

- Suporte apenas ao controle digital da porta 1.
- Física e IA simplificadas; um único SH-2 é usado.
- Sem salvamento em backup RAM.
- Desempenho e áudio ainda precisam de validação final em hardware real.
- Build cria região compatível ampla; timestep ajusta automaticamente entre NTSC 60 Hz e PAL 50 Hz.

## Status dos testes

| Alvo | Status |
| --- | --- |
| Build reproduzível Yaul/SH-2 | Passou localmente em 11/08/2026 |
| `make check`: dados, logo, ELF, ISO9660, CUE e CDDA | Passou localmente em 11/08/2026 |
| Mednafen | Abertura, título e jogo inicializados |
| Sega Saturn NTSC real | Pendente |
| Sega Saturn PAL real | Pendente |

Resultado em emulador não garante desempenho ou compatibilidade em console físico. Testes de hardware devem registrar console, método de carga, região e comportamento observado.

## CI e reprodutibilidade

Cada push e pull request executa geração de assets, build Yaul, validação, bloqueio de BIOS e upload de CUE/ISO/CDDA/ELF. Imagem de compilação e ações GitHub são fixadas por digest/commit.

Reprodutibilidade cobre toolchain e entradas. Bytes finais podem mudar quando imagem Yaul, Node, Makefile ou metadados do CD forem atualizados. Compare `SHA256SUMS.txt` do artefato da CI entre builds equivalentes.

## Licença

[MIT](LICENSE). Yaul e demais ferramentas mantêm suas próprias licenças.

Copyright © 2026 Eliel Felipe Junior.

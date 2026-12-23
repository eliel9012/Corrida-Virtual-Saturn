# Corrida Virtual Saturn

![Logo Corrida Virtual Saturn](assets/corrida-virtual-logo.png)

Jogo de corrida low-poly nativo para Sega Saturn, inspirado nos arcades de 1994. Feito em C com [Yaul](https://github.com/yaul-org/libyaul), sem JavaScript nem Three.js no console.

| Costa Sol | Serra Alta |
| --- | --- |
| ![Largada na Costa Sol](screenshots/costa-sol.png) | ![Nitro na Serra Alta](screenshots/serra-alta.png) |
| **Vale Rubro** | **Resultado** |
| ![Curva no Vale Rubro](screenshots/vale-rubro.png) | ![Tela de vitória com recorde](screenshots/resultado.png) |

| Título | Carro | Pista |
| --- | --- | --- |
| ![Tela de título](screenshots/titulo.png) | ![Escolha do carro](screenshots/carro.png) | ![Escolha da pista](screenshots/pista.png) |

Três pistas com morros, quatro carros, cinco rivais e três voltas. As telas acima são capturas do Mednafen, sem retoque.

## Como se joga

- **Curva puxa para fora.** Quanto mais rápido, mais força: vire contra ela, solte o acelerador ou derrape.
- **Derrapagem** (A + direção) segura o carro na curva fechada, perde menos velocidade e enche o nitro.
- **Vácuo:** cole atrás de um rival para ganhar velocidade e nitro.
- **Nitro** (X + C) rende mais nas retas. A largada é com um terço do tanque, no fim do grid.
- **Grama** freia até perto de 100 km/h.
- **Recordes** de corrida e de volta, por pista, ficam na memória interna do Saturn. O recorde de corrida só conta com vitória.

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
| Derrapar | A + direção | Espaço + setas |
| Nitro | X + C | Shift + `W` |
| Voltar à pista, devagar | Y | `R` |
| Confirmar/pausar | Start | Enter |

Todos os menus funcionam via controle digital. Mouse, clique e toque não são usados. Mapeamentos do Mednafen podem variar conforme a configuração local; pressione `Alt+Shift+1` para reconfigurar a porta 1.

## Conteúdo

- **Carros:** Falcon GT (equilibrado), Vortex R (veloz, direção pesada), Comet 16V (arranca e vira bem, menos final) e Phantom X (bom de tudo, pouco grip na derrapagem).
- **Pistas:** Costa Sol (mar e palmeiras), Serra Alta (pinheiros e picos nevados) e Vale Rubro (deserto ao entardecer).
- **Vídeo:** 320×224, cenário, estrada e carros em polígonos do VDP1; textos num plano bitmap do VDP2; céu em degradê, uma cor por linha. Cerca de 30 quadros por segundo no emulador.
- **Tempo:** as regras andam em passos fixos de 1/60 s. Quadro lento não deixa a corrida lenta, e o ritmo é o mesmo em NTSC e PAL.
- **Som:** motor com quatro marchas, pneus e bipes direto no SCSP; música original de quase um minuto em CDDA, sintetizada durante o build.
- **TV de tubo:** textos com contorno e hastes de 2 pixels, dentro da área segura.

## Estrutura

```text
saturn/main.c                 telas, menus, controle e painel da corrida
saturn/race.c                 regras: física, rivais, colisões e voltas
saturn/world.c                câmera, estrada, cenário e carros em 3D
saturn/gfx.c                  VDP1, plano de texto e céu do VDP2
saturn/sound.c                motor, pneus e bipes no SCSP; música do CD
saturn/save.c                 recordes na backup RAM
saturn/Makefile               metadados do CD e regras Yaul
saturn/generated/             headers gerados; não editar manualmente
tools/source-data.json        fonte de carros, pistas e paletas
tools/export_tracks.mjs       amostragem Catmull-Rom e exportação C
tools/export_logo.mjs         conversão PNG para textura RGB1555
tools/font.txt                fonte desenhada para o jogo
tools/gen_font.py             converte a fonte para C
tools/generate_audio.mjs      composição e síntese da música em CDDA
tools/emu_test.py             joga um roteiro no Mednafen e salva imagens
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

Para testar sem jogar, `tools/emu_test.py` compila uma cópia do jogo com o controle roteirizado, grava o Mednafen e salva uma imagem por segundo. O símbolo `@` liga um piloto automático que corre a prova inteira:

```sh
tools/emu_test.py teste "150:- 6:S 40:- 6:C 60:- 6:C 9000:@" 100 --firmware PASTA_DA_SUA_BIOS
```

Limitações atuais:

- Só o controle digital da porta 1.
- Um único SH-2 é usado.
- Desempenho, som e gravação ainda não foram testados em console real.

## Status dos testes

| Alvo | Status |
| --- | --- |
| Build Yaul/SH-2 e `make check` | Passou em 23/12/2026 |
| Mednafen: três pistas até o resultado, quatro carros, pausa, recomeço, saída | Passou em 23/12/2026 |
| Mednafen: recordes lidos depois de religar | Passou em 23/12/2026 |
| Mednafen: região PAL, 50 Hz | Menus e começo da corrida |
| Sega Saturn real, NTSC ou PAL | Pendente |

Emulador não garante desempenho nem compatibilidade no console. O roteiro para o teste real está em [docs/HARDWARE_TEST.md](docs/HARDWARE_TEST.md).

## CI e reprodutibilidade

Cada push e pull request executa geração de assets, build Yaul, validação, bloqueio de BIOS e upload de CUE/ISO/CDDA/ELF. Imagem de compilação e ações GitHub são fixadas por digest/commit.

Reprodutibilidade cobre toolchain e entradas. Bytes finais podem mudar quando imagem Yaul, Node, Makefile ou metadados do CD forem atualizados. Compare `SHA256SUMS.txt` do artefato da CI entre builds equivalentes.

## Licença

[MIT](LICENSE). Yaul e demais ferramentas mantêm suas próprias licenças.

© Eliel 2026

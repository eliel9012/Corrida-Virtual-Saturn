# Teste em emulador e hardware real

Objetivo: provar build, estrutura do disco, boot e comportamento do jogo sem distribuir BIOS. Resultado final exige Saturn real; emulador serve como teste rápido e diagnóstico.

## Smoke test

Pré-requisitos:

- Docker ativo para toolchain Yaul;
- Mednafen instalado (`brew install mednafen` no macOS);
- BIOS legal extraída do próprio console;
- sessão gráfica disponível para abrir emulador.

Execução:

```sh
SATURN_BIOS_DIR="$HOME/Downloads/Sega Saturn Bios (All Regions)" \
  ./scripts/smoke_test.sh
```

Teste faz:

1. `make check`: recompila e valida ELF SuperH, ISO9660, logo, dados e CDDA;
2. valida SGID `T-99901G` no cabeçalho IP.BIN;
3. exige CUE com exatamente duas faixas: dados + áudio;
4. procura BIOS somente fora do projeto e valida SHA-256;
5. cria links simbólicos temporários para BIOS num perfil Mednafen isolado;
6. inicia Mednafen por oito segundos, captura log e encerra processo com `TERM`, depois `KILL` se necessário;
7. apaga perfil temporário. BIOS nunca é copiada para repositório ou pacote.

Opções:

```sh
SMOKE_SECONDS=20 ./scripts/smoke_test.sh
SMOKE_REQUIRE_EMULATOR=1 ./scripts/smoke_test.sh
SMOKE_LOG_DIR=/caminho/para/logs ./scripts/smoke_test.sh
```

`SMOKE_SECONDS` aceita 1–120. `SMOKE_REQUIRE_EMULATOR=1` transforma ausência do Mednafen ou sessão gráfica em falha. Log padrão: `build/smoke-test/mednafen.log`.

Abrir sempre `saturn/corrida-virtual-saturn.cue`. Abrir ISO sozinho elimina faixa CDDA.

## Teste manual no Mednafen

```sh
make run
```

Checklist:

- copyright aparece primeiro: `© Eliel 2026`;
- logo aparece depois, sem corrupção de cor ou geometria;
- Start/C pula a abertura; `APERTE START` pisca no título;
- menus funcionam sem mouse;
- seletor mostra quatro carros e três pistas;
- contagem `3, 2, 1, JÁ!` dura 2,5 segundos;
- corrida inicia, completa três voltas e mostra resultado;
- cinco rivais aparecem e posição muda;
- três pistas carregam; morros não causam buracos persistentes na estrada;
- drift, nitro, vácuo, off-road, colisão e recuperação funcionam;
- faixa CDDA começa na corrida, permanece audível e reinicia sem silêncio longo;
- pausar e continuar não quebra música, cronômetro ou controle;
- motor, pneus e bipes são audíveis por baixo da música;
- recorde aparece na escolha da pista e continua lá depois de desligar o console.

Mapeamento esperado:

- D-pad: direção;
- C: acelerar;
- B: frear;
- A: drift;
- X: nitro;
- Y: recuperar;
- Start: confirmar/pausar.

No emulador, teclado precisa mapear essas entradas; jogo continua enxergando controle digital Saturn.

## Hardware real

### Fenrir, Satiator ou MODE

1. Execute `make package` e valide ZIP.
2. Mantenha juntos `corrida-virtual-saturn.cue`, `corrida-virtual-saturn.iso` e `02-race.raw`.
3. Copie pasta completa para mídia aceita pelo ODE.
4. Atualize firmware do ODE conforme fabricante.
5. Selecione arquivo CUE, não ISO.
6. Se firmware não aceitar CUE com ISO MODE1/2048 + RAW, converta imagem para formato documentado pelo fabricante; não altere imagem original de teste.

### CD-R

1. Use console preparado legalmente para executar homebrew.
2. Grave CUE como imagem em modo DAO; não grave arquivos como disco de dados comum.
3. Use mídia confiável e ative verificação pós-gravação.
4. Preserve faixa 01 de dados e faixa 02 de áudio.
5. Repita teste em outra mídia/unidade antes de atribuir falha ao jogo.

BIOS não acompanha mídia, ODE, release ou ZIP.

## Matriz de validação

Executar corrida completa em cada pista e região disponível.

| Área | NTSC-J | NTSC-U | PAL |
| --- | --- | --- | --- |
| Boot, copyright, logo e menu | ☐ | ☐ | ☐ |
| 3 pistas × 4 carros | ☐ | ☐ | ☐ |
| 5 rivais e 3 voltas | ☐ | ☐ | ☐ |
| Controle digital e pause | ☐ | ☐ | ☐ |
| CDDA: início, loop e volume | ☐ | ☐ | ☐ |
| Resultado e reinício | ☐ | ☐ | ☐ |
| Motor, pneus e bipes no SCSP | ☐ | ☐ | ☐ |
| Recordes depois de desligar | ☐ | ☐ | ☐ |

Checklist de desempenho:

- ☐ alvo de 30 FPS sustentado, medido durante volta inteira;
- ☐ sem quedas persistentes em largada, morros e seis carros visíveis;
- ☐ resposta de direção consistente; sem input perdido por vários frames;
- ☐ VDP1 sem polígonos presos, command-list quebrada ou flicker contínuo;
- ☐ HUD legível e estável;
- ☐ NTSC roda perto de 59,94 Hz; lógica, countdown e áudio mantêm duração correta;
- ☐ PAL roda a 50 Hz; física não fica mais lenta e imagem permanece enquadrada em 320×224;
- ☐ CD real/ODE toca faixa 02 sem seek excessivo, estalo ou dessincronia observável;
- ☐ corrida contínua por 20 minutos sem travar, degradar áudio ou corromper tela.

Registrar por teste: modelo/região do Saturn, revisão de placa, dispositivo ou mídia, firmware do ODE, saída de vídeo, controle, pista, carro, FPS mínimo percebido/medido e falhas reproduzíveis.

## Limites do emulador

Mednafen confirma boot, conteúdo do CUE, lógica e muitos usos de VDP1/VDP2/SCSP. Não prova desempenho físico final.

Diferenças que exigem console:

- contenção real de SH-2, VDP1, VDP2 e barramentos;
- tempo de seek e leitura de CD-ROM/ODE;
- sincronismo CDDA/SCSP e ruído na transição de faixa;
- latência, diagonais e rollover do controle digital;
- overscan, aspecto, entrelaçamento e comportamento PAL/NTSC da saída de vídeo;
- tolerância de command lists e DMA em revisões diferentes;
- mídia CD-R, unidade óptica e expansão/cartucho presentes no console.

Falha só no hardware: registrar vídeo, região, revisão, mídia/ODE e ponto exato. Reproduzir primeiro com mesma pista/carro; depois reduzir carga visual ou isolar CDDA. Aprovação final exige pelo menos um NTSC e, antes de release multi-região, um PAL real.

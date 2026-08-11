# Arquitetura

## Visão geral

Corrida Virtual Saturn é uma reescrita nativa do protótipo web. O console executa um loop C de estado, simulação e render; dados autorais de pistas e carros passam por ferramentas Node.js antes da compilação SH-2.

```text
tools/source-data.json
        |
        +-- export_tracks.mjs --> saturn/generated/tracks.h
        |
generate_audio.mjs -----------> saturn/audio-tracks/02-race.raw
                                      |
main.c + headers --> Yaul/GCC SH-2 --> ISO provisória
                                      |
finalize_audio.mjs <------------------+
        |
saturn/generated/audio.h --> relink/ISO --> fix_cue.mjs --> CUE + ISO + CDDA
```

## Plataforma e build

`saturn/Makefile` usa regras do Yaul para compilar `main.c`, gerar `IP.BIN`, criar ELF/binário SH-2 e montar imagem ISO/CUE. Metadados declaram título, data, periférico digital e regiões de destino.

O Makefile raiz encapsula toolchain na imagem Docker fixada por SHA-256. O mount do repositório fica em `/work`; a compilação ocorre em `/work/saturn`. `--platform linux/amd64` mantém mesma toolchain em hosts Intel e Apple Silicon.

`make build` segue estas etapas:

1. Amostra pistas e exporta carros para `tracks.h`.
2. Gera PCM/CDDA determinístico em `02-race.raw`.
3. Compila e monta primeira ISO usando `audio.h` bootstrap.
4. Calcula FAD, setores e frames da faixa a partir da ISO e CDDA.
5. Repete link/ISO e cálculo mais duas vezes para atingir ponto estável.
6. Normaliza referência CDDA no CUE e copia faixa para `saturn/02-race.raw`.

A faixa 1 contém dados MODE1/2048. A faixa 2 contém áudio PCM estéreo, 44,1 kHz, 16-bit little-endian, com pregap de 2 segundos. O jogo inicia a reprodução pelo CD Block usando valores gerados.

## Pipeline de pistas

`tools/source-data.json` é fonte canônica. Cada pista contém pontos de controle tridimensionais, incluindo elevação.

`export_tracks.mjs`:

- interpola circuito fechado com Catmull-Rom;
- gera exatamente 256 amostras por pista;
- quantiza posição em escala 1:16;
- calcula normal X/Z em escala 1:256;
- converte paleta RGB888 para RGB1555;
- emite arrays `static const`, adequados ao binário SH-2.

Potência de dois em `TRACK_SAMPLE_COUNT` permite wrap rápido por máscara durante projeção. Física usa progresso Q16; velocidade e deslocamento lateral usam Q8. Nenhum `float` participa do loop principal.

## Estados do jogo

```text
GAME_TITLE
    -> GAME_SELECT
    -> GAME_COUNTDOWN
    -> GAME_RACING <-> GAME_PAUSED
    -> GAME_FINISHED
       |-> repetir corrida
       `-> GAME_SELECT
```

Entrada vem do controle digital SMPC na porta 1. Interrupção de VBlank solicita INTBACK; loop principal processa periférico, atualiza estado, cria lista VDP1, escreve HUD e sincroniza VDP1/VDP2.

## Simulação

`player_t` guarda progresso, velocidade, faixa lateral, nitro, volta, tempo, posição e flags de condução. A especificação do carro define aceleração, velocidade máxima, direção, aderência de drift e capacidade de nitro.

Fluxo por frame em corrida:

1. Lê direção, acelerador, freio, drift, nitro e recuperação.
2. Atualiza velocidade e posição lateral em ponto fixo.
3. Aplica limite fora da pista.
4. Avança progresso e detecta cruzamento da linha de chegada.
5. Atualiza cinco rivais com velocidades-alvo e rubber band moderado.
6. Detecta vácuo e colisões por distância longitudinal/lateral.
7. Calcula posição e timers.
8. Mantém loop da faixa CDDA.

IA não executa busca geométrica. Cada rival segue amostras da pista, tem faixa lateral fixa e velocidade-alvo ajustada pela distância ao jogador. Escolha reduz custo e mantém comportamento determinístico.

## Renderização

Resolução lógica: 320×224, sem entrelaçamento.

VDP1 recebe até 420 comandos por frame:

- system clip e local coordinates;
- céu, terreno e montanhas como polígonos planos;
- 62 segmentos visíveis da estrada, amostrados de dois em dois;
- zebras, asfalto e linha central em quads;
- rivais com escala por profundidade;
- carros low-poly compostos por polígonos RGB1555;
- mesh polygons para sombras e chamas de nitro.

Projeção usa câmera atrás/acima da amostra atual. Tangente e normal pré-calculadas transformam coordenadas mundo para view space. Pontos atrás da câmera e rivais distantes são descartados.

VDP2 fornece cor de fundo e camada `dbgio` para menus/HUD. VDP1 tem prioridade de sprite 6. Ordem de emissão funciona como painter simplificado; estrada é desenhada do segmento distante para o próximo.

## Memória e limites

- `MAX_COMMANDS = 420`: lista VDP1 tem limite rígido; adição excedente é ignorada.
- `VISIBLE_SEGMENTS = 62`: controla custo da estrada.
- Três pistas usam 256 pontos quantizados cada.
- Carros são geometria procedural; nenhuma textura externa ocupa VRAM.
- Tabelas geradas permanecem somente leitura.
- SH-2 escravo não é usado no protótipo.

O frame chama sincronização completa de VDP1 e VDP2. Antes de aumentar detalhe, medir no Mednafen e em hardware real: tempo de frame, quantidade de comandos, overdraw e stalls do CD Block.

## Reprodutibilidade

Fontes determinísticas:

- JSON versionado;
- scripts Node sem dependências npm;
- geração de ruído usa fórmula inteira por índice, sem `Math.random()`;
- imagem Yaul fixada por digest;
- CI fixa revisões das GitHub Actions;
- `SHA256SUMS.txt` registra artefatos entregues.

Entradas externas proibidas na CI: BIOS, SDK Sega proprietário, ROM comercial e arquivos de usuário. BIOS participa somente da execução local no emulador, nunca do build.

## Extensões previstas

- Perfil de frame e contagem máxima real de comandos VDP1.
- Testes em Saturn NTSC real e ajuste PAL baseado em tempo.
- Migração de cenários estáticos para planos VDP2 quando trouxer ganho mensurável.
- Áudio de motor via SCSP, mantendo CDDA para música.
- Backup RAM para melhores tempos.
- Uso do SH-2 escravo somente após perfil provar gargalo paralelizável.

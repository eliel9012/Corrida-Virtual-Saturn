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
*.c + headers   --> Yaul/GCC SH-2 --> ISO provisória
                                      |
finalize_audio.mjs <------------------+
        |
saturn/generated/audio.h --> relink/ISO --> fix_cue.mjs --> CUE + ISO + CDDA
```

## Plataforma e build

`saturn/Makefile` usa regras do Yaul para compilar os seis módulos C, gerar `IP.BIN`, criar ELF/binário SH-2 e montar imagem ISO/CUE. Metadados declaram título, data, periférico digital e regiões de destino.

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

## Módulos

| Arquivo | Papel |
| --- | --- |
| `main.c` | telas, menus, controle, painel da corrida, laço principal |
| `race.c` | regras puras: não chama vídeo nem som, compila também no computador |
| `world.c` | câmera, estrada, cenário, carros |
| `gfx.c` | listas do VDP1, plano de texto e céu do VDP2 |
| `sound.c` | SCSP e faixa do CD |
| `save.c` | backup RAM |

## Estados

```text
ST_COPYRIGHT -> ST_TITLE -> ST_CAR <-> ST_TRACK -> ST_COUNTDOWN -> ST_RACE <-> ST_PAUSE
                                          ^                           |
                                          +------- ST_RESULT <--------+
```

## Tempo

A interrupção de VBlank só conta campos de TV e pede o controle ao SMPC. A cada quadro desenhado, o laço principal roda `race_tick()` tantas vezes quantos passos de 1/60 s tiverem passado (em PAL, 60 passos para cada 50 campos). Corrida, contagem e cronômetro têm o mesmo ritmo a 30 ou a 20 quadros por segundo. Depois de uma parada longa, no máximo oito passos são recuperados.

## Simulação

Progresso em amostras da pista (Q16), velocidade e posição lateral em Q8; sem `float`.

1. Direção, acelerador, freio, derrapagem e nitro mudam velocidade e posição lateral.
2. A curva empurra o carro para fora com o quadrado da velocidade. O que passa de um terço do grip vira perda de velocidade, bem menor numa derrapagem.
3. Rivais têm velocidade própria, freiam em curva, desviam de quem está à frente e recebem ajuste pequeno pela distância ao jogador.
4. Vácuo e colisões usam distância longitudinal e lateral.

A dificuldade foi ajustada com `race.c` compilado no computador e motoristas simulados de quatro níveis nas doze combinações de pista e carro: quem só acelera chega em sexto; quem dirige bem e usa nitro quase sempre vence.

## Vídeo

Resolução de 320×224, sem entrelaçamento.

- **Câmera:** segue a curva da pista, calculada uma vez por quadro.
- **Estrada:** 46 fatias, curtas perto e longas longe, sempre nas mesmas amostras para não tremer. Cada ponto usa uma divisão, feita pelo divisor de hardware do SH-2. A fatia que cruza a câmera e a que cruza a base da tela são cortadas, pois o VDP1 gasta tempo também com pixels invisíveis.
- **Ordem:** do fundo para a frente; cenário e rivais entram junto da fatia em que estão, e morros os escondem.
- **Carros:** 30 faces em cor chapada, com descarte das faces de trás e ordenação por profundidade. Ao longe viram três blocos.
- **Paralelo:** o VDP1 desenha um quadro enquanto o SH-2 monta o próximo, em duas listas de comandos. A troca só ocorre com o desenho pronto, então o quadro nunca aparece pela metade.
- **VDP2:** NBG0 é um bitmap de 256 cores com os textos, com prioridade sobre o VDP1. Só as linhas alteradas são copiadas por DMA. A tela de fundo guarda uma cor por linha: céu em degradê sem custo de desenho.

## Som

O 68000 fica desligado. O SH-2 escreve três ondas curtas na RAM de som (motor, ruído e bipe) e controla altura e volume de cada canal do SCSP. A música é a faixa 2 do CD, em repetição pelo próprio CD Block.

## Recordes

Arquivo `CORRIDAVIRT` na memória interna, pela biblioteca de backup da BIOS. O jogo nunca formata a memória. Sem memória, ou com ela cheia, os recordes valem até desligar.

## Limites

- `MAX_COMMANDS = 800` por quadro; o que passar disso é ignorado.
- Três pistas de 256 pontos cada.
- O SH-2 escravo não é usado.

## Reprodutibilidade

Fontes determinísticas:

- JSON versionado;
- scripts Node e Python sem dependências externas;
- geração de ruído usa fórmula inteira por índice, sem `Math.random()`;
- imagem Yaul fixada por digest;
- CI fixa revisões das GitHub Actions;
- `SHA256SUMS.txt` registra artefatos entregues.

Entradas externas proibidas na CI: BIOS, SDK Sega proprietário, ROM comercial e arquivos de usuário. BIOS participa somente da execução local no emulador, nunca do build.

## Próximos passos

- Medir quadros por segundo e contenção de barramento em Saturn real, NTSC e PAL.
- Usar o SH-2 escravo só se a medição mostrar gargalo de CPU.

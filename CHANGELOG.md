# Changelog

Mudanças relevantes deste projeto serão registradas aqui. Formato baseado em [Keep a Changelog](https://keepachangelog.com/pt-BR/1.1.0/) e versões seguem [Versionamento Semântico](https://semver.org/lang/pt-BR/).

## [Não lançado]

### Planejado

- Validação e perfil em Sega Saturn NTSC e PAL reais.

## [1.0.0] - 2026-12-23

### Adicionado

- Cenário por pista: mar e palmeiras, pinheiros e picos nevados, deserto; placas de curva e pórtico de largada.
- Carros em 3D com sombra, luz de freio, chama de nitro e poeira.
- Minimapa, barra de nitro, melhor volta e avisos de vácuo, derrapagem e grama.
- Recordes de corrida e de volta por pista na backup RAM.
- Som de motor com marchas, pneus e bipes no SCSP.
- Música nova, composta para o jogo, com quase um minuto.
- Vitrine do carro com barras de desempenho e mapa da pista nos menus.
- Fonte própria para TV de tubo, com acentos.
- `tools/emu_test.py`: teste roteirizado no Mednafen, com piloto automático.

### Alterado

- Motor de corrida refeito: estrada completa até a base da tela, com morros que escondem o que está atrás.
- Regras em passos fixos de 1/60 s: a corrida não fica mais lenta quando o desenho atrasa.
- Curvas empurram o carro para fora: só segurar o acelerador não termina mais a prova.
- Rivais largam à frente, desviam e disputam posição.
- `main.c` dividido em seis módulos.
- Direitos autorais: © Eliel 2026.

### Corrigido

- A pista terminava no meio da tela e o carro corria sobre a grama.
- Painel cortado na borda superior e texto ilegível sobre o cenário.
- Contagem regressiva três vezes mais lenta que o previsto.

## [0.1.0] - 2026-08-11

### Adicionado

- Port nativo em C e Yaul para Sega Saturn.
- Três pistas com elevação: Costa Sol, Serra Alta e Vale Rubro.
- Quatro carros selecionáveis e cinco rivais controlados por IA.
- Física arcade com drift, nitro, vácuo, colisões e recuperação.
- Menus totalmente controláveis pelo controle digital.
- Sequência de copyright e logo oficial antes da tela inicial.
- Render low-poly em 320×224 usando VDP1 e VDP2.
- Música CDDA e pipeline determinístico de assets.
- Build reproduzível em container, validações automáticas e CI.
- Pacote CUE/ISO/CDDA sem BIOS ou SDK proprietário.

[Não lançado]: https://github.com/eliel9012/Corrida-Virtual-Saturn/compare/v1.0.0...HEAD
[1.0.0]: https://github.com/eliel9012/Corrida-Virtual-Saturn/releases/tag/v1.0.0

# Como contribuir

Contribuições são bem-vindas. Abra uma issue antes de mudanças grandes para alinhar escopo, limites do hardware e formato dos dados.

## Ambiente

Requisitos e instalação estão no [README](README.md). Depois de clonar:

```sh
make build
make check
```

Ambos os comandos devem passar antes do pull request.

## Fluxo

1. Crie branch curta a partir de `main`.
2. Faça mudança focada; não misture refatoração sem relação.
3. Atualize documentação e `CHANGELOG.md` quando houver mudança visível.
4. Execute `make build` e `make check`.
5. Abra pull request descrevendo comportamento, testes e impacto no Saturn.

Commits claros são preferidos, por exemplo: `fix: acelera contagem regressiva`.

## Código e assets

- Preserve C compatível com toolchain SH-2 fixada pelo projeto.
- Evite ponto flutuante no loop principal.
- Respeite limites de comandos VDP1, RAM e VRAM documentados.
- Edite `tools/source-data.json`; não altere headers gerados manualmente.
- Mantenha geradores determinísticos.
- Assets novos precisam de autoria ou licença compatível documentada.
- Menus devem continuar operáveis por controle digital, sem mouse ou toque.

## Testes em hardware

Ao testar em console real, informe:

- modelo/região do console;
- NTSC ou PAL;
- método de carga usado;
- versão/commit testado;
- resultado de vídeo, áudio, controles e estabilidade;
- trecho ou fase onde problema ocorreu.

Não publique dumps de BIOS, SDK Sega proprietário, ROMs comerciais ou chaves.

## Pull requests

Pull request deve incluir:

- objetivo e mudança observável;
- comandos de validação executados;
- captura ou vídeo quando mudar apresentação;
- resultado em emulador e, quando disponível, hardware real;
- riscos de desempenho ou compatibilidade.

Ao contribuir, você concorda que sua contribuição será distribuída sob licença [MIT](LICENSE).

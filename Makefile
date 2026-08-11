YAUL_IMAGE := ijacquez/yaul@sha256:b6d272204767cd0a734139dd3a2ab298ef5912fb7b7224b78e6d9fac1a7825a6
DOCKER_RUN := docker run --rm --platform linux/amd64 -v "$(CURDIR):/work" -w /work/saturn $(YAUL_IMAGE)

.DEFAULT_GOAL := build
.NOTPARALLEL:
.PHONY: all assets build clean check run package check-tools

all: build

check-tools:
	@command -v node >/dev/null || { echo "Erro: node ausente." >&2; exit 127; }
	@command -v docker >/dev/null || { echo "Erro: docker ausente." >&2; exit 127; }
	@docker info >/dev/null 2>&1 || { echo "Erro: Docker daemon indisponivel." >&2; exit 1; }

assets: check-tools
	node tools/export_tracks.mjs
	node tools/generate_audio.mjs

build: check-tools
	./scripts/build.sh

clean: check-tools
	$(DOCKER_RUN) $(MAKE) clean

check: build
	./scripts/check.sh

run: check
	./scripts/run.sh

package: check
	./scripts/package.sh

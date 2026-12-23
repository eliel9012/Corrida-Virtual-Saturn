THIS_ROOT:=$(shell dirname $(realpath $(lastword $(MAKEFILE_LIST))))

ifeq ($(strip $(YAUL_INSTALL_ROOT)),)
  $(error Undefined YAUL_INSTALL_ROOT)
endif

include $(YAUL_INSTALL_ROOT)/share/build.pre.mk

BUILTIN_ASSETS= \
	assets/LOGO.TEX;asset_logo_tex

SH_PROGRAM:= corrida-virtual-saturn
SH_SRCS:= main.c gfx.c world.c race.c sound.c save.c

SH_CFLAGS+= -O2 -I. -Igenerated -Wall -Wextra $(EXTRA)
SH_LDFLAGS+=

IP_VERSION:= V1.000
IP_RELEASE_DATE:= 20261223
IP_AREAS:= JTUBKAEL
IP_PERIPHERALS:= J
IP_TITLE:= CORRIDA VIRTUAL SATURN
IP_MASTER_STACK_ADDR:= 0x06004000
IP_SLAVE_STACK_ADDR:= 0x06001E00
IP_1ST_READ_ADDR:= 0x06004000
IP_1ST_READ_SIZE:= 0

include $(YAUL_INSTALL_ROOT)/share/build.post.iso-cue.mk

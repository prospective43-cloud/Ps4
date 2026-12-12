TITLE       := NOVA
VERSION     := 6.30
TITLE_ID    := NOVA00001
CONTENT_ID  := IV0000-NOVA00001_00-NOVAPS4APP000000
LIBS        := -lc -lkernel -lSceVideoOut -lScePad -lSceUserService -lSceNet -lSceHttp -lSceSsl -lSceSysmodule
TOOLCHAIN   := $(OO_PS4_TOOLCHAIN)
INTDIR      := build
CFILES      := $(wildcard src/*.c)
OBJS        := $(patsubst src/%.c,$(INTDIR)/%.o,$(CFILES))
CFLAGS      := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -c -isysroot $(TOOLCHAIN) -isystem $(TOOLCHAIN)/include -Isrc -O2 -Wall -Wextra -MMD -MP
LDFLAGS     := -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x --eh-frame-hdr -L$(TOOLCHAIN)/lib $(LIBS) $(TOOLCHAIN)/lib/crt1.o
PLATFORM    ?= linux
BINDIR      := $(TOOLCHAIN)/bin/$(PLATFORM)
.PHONY: all clean pkg
.DELETE_ON_ERROR:
-include $(OBJS:.o=.d)
.DEFAULT_GOAL := all
all: pkg
$(INTDIR):
	mkdir -p $(INTDIR)
$(INTDIR)/%.o: src/%.c Makefile | $(INTDIR)
	clang $(CFLAGS) -o $@ $<
eboot.bin: $(OBJS)
	ld.lld $(OBJS) -o $(INTDIR)/app.elf $(LDFLAGS)
	test -s $(INTDIR)/app.elf
	$(BINDIR)/create-fself -in=$(INTDIR)/app.elf --out=$(INTDIR)/app.oelf --eboot "$@" --paid 0x3800000000000011
	test -s "$@"
	python3 scripts/validate_build.py --self "$@"
sce_sys/param.sfo: Makefile
	mkdir -p sce_sys
	$(BINDIR)/PkgTool.Core sfo_new $@
	$(BINDIR)/PkgTool.Core sfo_setentry $@ APP_TYPE --type Integer --maxsize 4 --value 1
	$(BINDIR)/PkgTool.Core sfo_setentry $@ APP_VER --type Utf8 --maxsize 8 --value '$(VERSION)'
	$(BINDIR)/PkgTool.Core sfo_setentry $@ ATTRIBUTE --type Integer --maxsize 4 --value 0
	$(BINDIR)/PkgTool.Core sfo_setentry $@ CATEGORY --type Utf8 --maxsize 4 --value gd
	$(BINDIR)/PkgTool.Core sfo_setentry $@ CONTENT_ID --type Utf8 --maxsize 48 --value '$(CONTENT_ID)'
	$(BINDIR)/PkgTool.Core sfo_setentry $@ DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
	$(BINDIR)/PkgTool.Core sfo_setentry $@ SYSTEM_VER --type Integer --maxsize 4 --value 0
	$(BINDIR)/PkgTool.Core sfo_setentry $@ TITLE --type Utf8 --maxsize 128 --value '$(TITLE)'
	$(BINDIR)/PkgTool.Core sfo_setentry $@ TITLE_ID --type Utf8 --maxsize 12 --value '$(TITLE_ID)'
	$(BINDIR)/PkgTool.Core sfo_setentry $@ VERSION --type Utf8 --maxsize 8 --value '$(VERSION)'
sce_sys/icon0.png: package-assets/icon0.png
	cp $< $@
pkg.gp4: eboot.bin sce_sys/param.sfo sce_sys/icon0.png
	$(BINDIR)/create-gp4 -out $@ --content-id=$(CONTENT_ID) --files "eboot.bin sce_sys/param.sfo sce_sys/icon0.png"
$(CONTENT_ID).pkg: pkg.gp4
	$(BINDIR)/PkgTool.Core pkg_build $< .
pkg: $(CONTENT_ID).pkg
clean:
	rm -rf $(INTDIR) eboot.bin pkg.gp4 sce_sys/param.sfo sce_sys/icon0.png $(CONTENT_ID).pkg

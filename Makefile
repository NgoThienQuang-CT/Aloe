SCRIPT ?=
MODE   ?= debug

.PHONY: all build release format run test tidy clean

all: build

build:
	xmake f -m $(MODE) -y
	xmake build

release:
	xmake f -m release -y
	xmake build
	rm -rf bin && mkdir -p bin
	cp build/linux/x86_64/release/aloe bin/aloe
	cp build/linux/x86_64/release/libaloe-lib.a bin/aloelib.a
	cp src/aloe.h bin/aloe.h

format:
	xmake format

run: build
	xmake run aloe $(SCRIPT)

test: build
	xmake test -v

tidy: build
	xmake check clang.tidy -j $$(nproc)

clean:
	xmake clean -a
	rm -rf build .xmake bin

#!/usr/bin/env bash
# mayhem/build.sh — build picom's fuzz targets (ASan+UBSan, libFuzzer + standalone) and its
# in-source unit tests (normal flags). Re-runnable and offline: every dependency is an apt package.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SRC:=/mayhem}"
: "${CC:=clang}"
SANITIZER_FLAGS="${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g}"
: "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${STANDALONE_FUZZ_MAIN:=/opt/mayhem/StandaloneFuzzTargetMain.c}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${COVERAGE_FLAGS:=}"
: "${MAYHEM_JOBS:=$(nproc)}"
cd "$SRC"

# Build dirs live under build/ (gitignored upstream), so `git clean -ffdX` removes them.
MESON_OPTS=(-Dopengl=false -Ddbus=false -Dwith_docs=false -Dregex=true -Dcompton=false
            --wrap-mode=nodownload --buildtype=plain)

setup() {  # setup <dir> <cflags> <ldflags> [extra meson opts...] — fresh configure every run (idempotent)
  local dir="$1" cflags="$2" ldflags="$3"; shift 3
  rm -rf "$dir"
  CFLAGS="$cflags" LDFLAGS="$ldflags" meson setup "${MESON_OPTS[@]}" "$@" "$dir" .
}

# 1) Sanitized + coverage-instrumented objects of every picom source. CONFIG_FUZZER is picom's own
#    switch for fuzz builds (renames main -> no_main, as upstream's c2_fuzz target does). Only the
#    objects are built: the picom executable itself can't link without a main.
FUZZ_CFLAGS="-O1 $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link -DCONFIG_FUZZER"
setup build/mayhem-fuzz "$FUZZ_CFLAGS" "$SANITIZER_FLAGS"
mapfile -t OBJS < <(ninja -C build/mayhem-fuzz -t targets all | sed -n 's|^\(src/picom\.p/[^:]*\.o\):.*|\1|p')
[ "${#OBJS[@]}" -gt 10 ] || { echo "picom objects not found" >&2; exit 1; }
ninja -C build/mayhem-fuzz -j"$MAYHEM_JOBS" "${OBJS[@]}"

LIBS="$(pkg-config --libs libconfig pixman-1 x11 x11-xcb xcb-image xcb-renderutil xcb-util \
        xcb xcb-composite xcb-damage xcb-glx xcb-present xcb-randr xcb-render xcb-shape xcb-sync \
        xcb-xfixes libpcre2-8) -lev -lm -ldl -lpthread"
INC=(-I src -I include -I subprojects/test.h -I build/mayhem-fuzz/src -I build/mayhem-fuzz)
HCFLAGS="-O1 $SANITIZER_FLAGS $DEBUG_FLAGS -std=gnu11 -D_GNU_SOURCE -DCONFIG_FUZZER $(pkg-config --cflags libconfig pixman-1 libpcre2-8)"

$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.c -o build/mayhem-fuzz/lsan_off.o
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o build/mayhem-fuzz/standalone_main.o
FUZZ_OBJS=("${OBJS[@]/#/build/mayhem-fuzz/}")
for h in c2_fuzz config_fuzz cli_fuzz script_fuzz; do
  $CC $HCFLAGS "${INC[@]}" -fsanitize=fuzzer-no-link -c "mayhem/harnesses/$h.c" -o "build/mayhem-fuzz/$h.o"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "build/mayhem-fuzz/$h.o" "${FUZZ_OBJS[@]}" \
      build/mayhem-fuzz/lsan_off.o $LIBS -o "$SRC/$h"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS "build/mayhem-fuzz/$h.o" build/mayhem-fuzz/standalone_main.o \
      "${FUZZ_OBJS[@]}" build/mayhem-fuzz/lsan_off.o $LIBS -fsanitize=fuzzer-no-link -o "$SRC/$h-standalone"
done

# 2) picom's own unit tests (TEST_CASEs compiled in with -Dunittest=true), normal flags.
setup build/mayhem-unittest "-O1 -g $COVERAGE_FLAGS" "$COVERAGE_FLAGS" -Dunittest=true
ninja -C build/mayhem-unittest -j"$MAYHEM_JOBS" src/picom

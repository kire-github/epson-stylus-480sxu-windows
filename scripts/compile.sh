#!/usr/bin/env bash
#
# Compile Gutenprint and epson480.exe for Windows. Runs inside the container that build.sh starts.
#
#   /src      our C sources (read-only)
#   /build    the downloads; the package is written to /build/Epson480
set -euo pipefail

TARGET="x86_64-w64-mingw32"
GUTENPRINT_DIR="/tmp/gutenprint"
PACKAGE_DIR="/build/Epson480"
PROGRAM_DIR="${PACKAGE_DIR}/program"
LICENSE_DIR="${PACKAGE_DIR}/licenc"

install_tools() {
    export DEBIAN_FRONTEND=noninteractive

    apt-get update -qq
    apt-get install -y -qq --no-install-recommends \
        build-essential \
        gcc-mingw-w64-x86-64 \
        p7zip-full \
        pkg-config \
        xz-utils >/dev/null
}

# Usage: run_logged <log file> <command>...
run_logged() {
    local log_file="$1"
    shift

    if ! "$@" >"${log_file}" 2>&1; then
        tail -n 40 "${log_file}" >&2
        exit 1
    fi
}

# Only the library itself is needed, so everything optional is switched off.
build_gutenprint() {
    local options=(
        --host="${TARGET}"
        --enable-static
        --disable-shared
        --disable-nls
        --disable-samples
        --disable-test
        --disable-testpattern
        --disable-escputil
        --disable-libgutenprintui2
        --without-cups
        --without-doc
        --without-gimp2
        --without-readline
        CFLAGS=-O2
    )

    mkdir -p "${GUTENPRINT_DIR}"
    tar -xf /build/gutenprint.tar.xz -C "${GUTENPRINT_DIR}" --strip-components=1

    cd "${GUTENPRINT_DIR}"
    run_logged /tmp/configure.log ./configure "${options[@]}"
    run_logged /tmp/make.log make -j"$(nproc)" -C src/main
}

# The menu text is stored in code page 852 (Hungarian); see maintenance.c.
build_program() {
    mkdir -p "${PROGRAM_DIR}"

    "${TARGET}-gcc" -O2 -s -static -Wall -Wextra -Werror -fexec-charset=CP852 \
        -I"${GUTENPRINT_DIR}/include" \
        /src/*.c \
        "${GUTENPRINT_DIR}/src/main/.libs/libgutenprint.a" \
        -lws2_32 -lsetupapi \
        -o "${PROGRAM_DIR}/epson480.exe"
}

# The printer descriptions that Gutenprint reads at run time.
copy_printer_data() {
    local data_dir="${PROGRAM_DIR}/xml"

    mkdir -p "${data_dir}"
    cp -r "${GUTENPRINT_DIR}"/src/xml/{dither,escp2,papers,printers} "${data_dir}/"

    find "${data_dir}" \( -name "Makefile*" -o -name "*.c" -o -name "*.o" \) -delete
}

# Usage: extract_from_ghostscript <destination> <file>...
extract_from_ghostscript() {
    local destination="$1"
    shift

    7z e -y -o"${destination}" /build/ghostscript.exe "$@" >/dev/null
}

# Ghostscript needs the Visual C++ runtime, which a fresh Windows lacks.
add_ghostscript() {
    extract_from_ghostscript "${PROGRAM_DIR}" bin/gsdll64.dll bin/gswin64c.exe
    extract_from_ghostscript "${PACKAGE_DIR}" vcredist_x64.exe
}

add_licenses() {
    mkdir -p "${LICENSE_DIR}/src"

    extract_from_ghostscript "${LICENSE_DIR}" doc/COPYING
    mv "${LICENSE_DIR}/COPYING" "${LICENSE_DIR}/AGPL-3.0-ghostscript.txt"

    cp "${GUTENPRINT_DIR}/COPYING" "${LICENSE_DIR}/GPL-2.0-gutenprint-epson480.txt"
    cp /src/*.[ch] "${LICENSE_DIR}/src/"
}

install_tools
build_gutenprint
build_program
copy_printer_data
add_ghostscript
add_licenses

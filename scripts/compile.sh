#!/usr/bin/env bash
#
# Compile everything for Windows and put the packages together. Runs inside the container that build.sh starts.
#
#   /project    this project (read-only)
#   /build      the downloads; the packages are written to /build/<language>/Epson480
set -euo pipefail

TARGET="x86_64-w64-mingw32"
GUTENPRINT_DIR="/tmp/gutenprint"
HUNGARIAN_DIR="/tmp/hungarian"
ENGLISH_DIR="/tmp/english"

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

prepare_hungarian() {
    mkdir -p "${HUNGARIAN_DIR}"
    cp -r /project/src /project/telepito "${HUNGARIAN_DIR}/"
}

prepare_english() {
    cp -r "${HUNGARIAN_DIR}" "${ENGLISH_DIR}"
    rm "${ENGLISH_DIR}/telepito/OLVASS_EL.txt"

    perl /project/scripts/translate.pl /project/english/translations.txt "${ENGLISH_DIR}"/src/*.[chr]* "${ENGLISH_DIR}"/telepito/*
    cp /project/english/README.txt "${ENGLISH_DIR}/telepito/"
}

# The print service, epson480.exe, and the maintenance window, epson480w.exe.
build_programs() {
    local source_dir="$1"
    local program_dir="$2"
    local options=(-O2 -s -static -Wall -Wextra -Werror)

    cd "${source_dir}"

    "${TARGET}-gcc" "${options[@]}" -I"${GUTENPRINT_DIR}/include" \
        main.c service.c render.c ghostscript.c settings.c usb.c log.c \
        "${GUTENPRINT_DIR}/src/main/.libs/libgutenprint.a" \
        -lws2_32 -lsetupapi \
        -o "${program_dir}/epson480.exe"

    "${TARGET}-windres" window.rc /tmp/window.o
    "${TARGET}-gcc" "${options[@]}" -mwindows -DUNICODE -D_UNICODE \
        window.c question.c tanks.c layout.c maintenance.c cartridge.c status.c d4.c settings.c usb.c log.c \
        /tmp/window.o \
        -lsetupapi -lcomctl32 -lwinspool \
        -o "${program_dir}/epson480w.exe"
}

# The printer descriptions that Gutenprint reads at run time.
copy_printer_data() {
    local data_dir="$1"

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
    local package_dir="$1"

    extract_from_ghostscript "${package_dir}/program" bin/gsdll64.dll bin/gswin64c.exe
    extract_from_ghostscript "${package_dir}" vcredist_x64.exe
}

# The readme gets CRLF line endings and a byte order mark, for the Notepad of older Windows versions.
add_installer() {
    local installer_dir="$1"
    local package_dir="$2"
    local readme

    cp "${installer_dir}"/* "${package_dir}/"

    for readme in "${package_dir}"/*.txt; do
        sed -i -e 's/$/\r/' -e '1s/^/\xef\xbb\xbf/' "${readme}"
    done
}

add_licenses() {
    local source_dir="$1"
    local license_dir="$2"

    mkdir -p "${license_dir}"

    extract_from_ghostscript "${license_dir}" doc/COPYING
    mv "${license_dir}/COPYING" "${license_dir}/AGPL-3.0-ghostscript.txt"

    cp "${GUTENPRINT_DIR}/COPYING" "${license_dir}/GPL-2.0-gutenprint-epson480.txt"
    cp -r "${source_dir}" "${license_dir}/src"
}

# Usage: build_package <language> <prepared folder> <name of the license folder>
build_package() {
    local package_dir="/build/$1/Epson480"
    local prepared_dir="$2"
    local license_name="$3"

    rm -rf "${package_dir}"
    mkdir -p "${package_dir}/program"

    build_programs "${prepared_dir}/src" "${package_dir}/program"
    copy_printer_data "${package_dir}/program/xml"
    add_ghostscript "${package_dir}"
    add_installer "${prepared_dir}/telepito" "${package_dir}"
    add_licenses "${prepared_dir}/src" "${package_dir}/${license_name}"
}

install_tools
build_gutenprint

prepare_hungarian
build_package hungarian "${HUNGARIAN_DIR}" licenc

prepare_english
build_package english "${ENGLISH_DIR}" licenses

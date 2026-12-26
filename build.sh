#!/usr/bin/env bash
#
# Build the packages for the Windows PC: Epson480.zip (Hungarian) and Epson480-English.zip.
#
# Usage: ./build.sh      needs Docker, curl and zip
#
# Downloads and intermediate files stay in build/, so a second run is faster.
set -euo pipefail

GUTENPRINT_URL="https://downloads.sourceforge.net/gimp-print/gutenprint-5.3.5.tar.xz"
GUTENPRINT_SHA256="f5a9f47de28530b1ae2069cfbc647a9a641baeeabe809bb0ef2b3ec5b9668d70"
GHOSTSCRIPT_URL="https://github.com/ArtifexSoftware/ghostpdl-downloads/releases/download/gs10081/gs10081w64.exe"
GHOSTSCRIPT_SHA256="e661bfbbbbbd3935a5b6f26dd5e5856e3b1434288178a1132be1cdd5fc28adb8"

PROJECT_DIR="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="${PROJECT_DIR}/build"

# Download a file unless it is already there, and verify it either way.
download() {
    local url="$1"
    local sha256="$2"
    local file="$3"

    if [[ ! -f "${file}" ]]; then
        echo "Downloading ${url##*/}"
        curl -fsSL -o "${file}" "${url}"
    fi

    echo "${sha256}  ${file}" | shasum -a 256 -c - >/dev/null
}

# Cross-compile for Windows in a throwaway Debian container.
compile() {
    echo "Compiling for 64-bit Windows"

    docker run --rm \
        --volume "${PROJECT_DIR}:/project:ro" \
        --volume "${BUILD_DIR}:/build" \
        debian:trixie /project/scripts/compile.sh
}

# Usage: create_zip <language> <zip file>
create_zip() {
    local language_dir="${BUILD_DIR}/$1"
    local zip_file="${PROJECT_DIR}/$2"

    rm -f "${zip_file}"
    (cd "${language_dir}" && zip -qr "${zip_file}" Epson480)

    echo "Built ${zip_file}"
}

mkdir -p "${BUILD_DIR}"
download "${GUTENPRINT_URL}" "${GUTENPRINT_SHA256}" "${BUILD_DIR}/gutenprint.tar.xz"
download "${GHOSTSCRIPT_URL}" "${GHOSTSCRIPT_SHA256}" "${BUILD_DIR}/ghostscript.exe"
compile
create_zip hungarian Epson480.zip
create_zip english Epson480-English.zip

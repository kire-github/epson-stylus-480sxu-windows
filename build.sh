#!/usr/bin/env bash
#
# Build Epson480.zip, the package for the Windows PC.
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
PACKAGE_DIR="${BUILD_DIR}/Epson480"
ZIP_FILE="${PROJECT_DIR}/Epson480.zip"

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
    rm -rf "${PACKAGE_DIR}"

    docker run --rm \
        --volume "${PROJECT_DIR}/src:/src:ro" \
        --volume "${PROJECT_DIR}/scripts:/scripts:ro" \
        --volume "${BUILD_DIR}:/build" \
        debian:trixie /scripts/compile.sh
}

# The readme gets CRLF line endings and a byte order mark, for the Notepad of older Windows versions.
add_installer() {
    local readme="OLVASS_EL.txt"

    cp "${PROJECT_DIR}"/telepito/*.cmd "${PROJECT_DIR}"/telepito/*.ps1 "${PACKAGE_DIR}/"

    {
        printf '\xef\xbb\xbf'
        sed $'s/$/\r/' "${PROJECT_DIR}/telepito/${readme}"
    } >"${PACKAGE_DIR}/${readme}"
}

create_zip() {
    rm -f "${ZIP_FILE}"
    (cd "${BUILD_DIR}" && zip -qr "${ZIP_FILE}" "$(basename "${PACKAGE_DIR}")")

    echo "Built ${ZIP_FILE}"
}

mkdir -p "${BUILD_DIR}"
download "${GUTENPRINT_URL}" "${GUTENPRINT_SHA256}" "${BUILD_DIR}/gutenprint.tar.xz"
download "${GHOSTSCRIPT_URL}" "${GHOSTSCRIPT_SHA256}" "${BUILD_DIR}/ghostscript.exe"
compile
add_installer
create_zip

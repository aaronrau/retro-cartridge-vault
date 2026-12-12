#!/usr/bin/env bash
# Re-download every SDK, demo repo and datasheet this project was built from.
# Pinned to the exact commits/tags used, so a fresh clone of this repo can be rebuilt.
#
#   tools/fetch_resources.sh            # everything
#   tools/fetch_resources.sh idf        # only ESP-IDF + toolchain
#   tools/fetch_resources.sh sam        # only the SAM TTS sources for the firmware
#   tools/fetch_resources.sh piper      # PC-side test tools: Piper TTS + voices, g2p_en (tools venv)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

IDF_TAG="v5.5.6"

clone_at() {  # url dir commit
    local url="$1" dir="$2" rev="$3"
    if [ -d "$dir/.git" ]; then echo "exists: $dir"; return; fi
    git clone -q "$url" "$dir"
    git -C "$dir" checkout -q "$rev"
    echo "cloned: $dir @ $rev"
}

fetch_idf() {
    mkdir -p sdk
    if [ ! -d sdk/esp-idf ]; then
        git clone -q -b "$IDF_TAG" --depth 1 --recursive --shallow-submodules -j 8 \
            https://github.com/espressif/esp-idf.git sdk/esp-idf
    fi
    (cd sdk/esp-idf && ./install.sh esp32s3)
    python3 -m venv .venv-tools && .venv-tools/bin/pip install -q esptool
}

fetch_refs() {
    mkdir -p resources/waveshare-demo resources/datasheets resources/tts-src
    # Board vendor demos (1.75C is our board; 1.75 kept for comparison: different pins!)
    clone_at https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C.git resources/waveshare-demo/ESP32-S3-Touch-AMOLED-1.75C c2f5ee1
    clone_at https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75.git  resources/waveshare-demo/ESP32-S3-Touch-AMOLED-1.75  5481619
    # Speech recognition (MultiNet) source + models
    clone_at https://github.com/espressif/esp-sr.git resources/esp-sr-src bb552f1
    # Tiny TTS engines evaluated
    clone_at https://github.com/s-macke/SAM.git               resources/tts-src/SAM-smacke a7b36ef
    clone_at https://github.com/earlephilhower/ESP8266SAM.git resources/tts-src/ESP8266SAM bb3e255
    clone_at https://github.com/DiUS/esp-picotts.git          resources/tts-src/esp-picotts-DiUS 4ff0437

    local W=https://files.waveshare.com/wiki/common
    local files=(
        "https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C/raw/main/hardware/schematic/ESP32-S3-Touch-AMOLED-1.75C-schematic.pdf"
        "https://files.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-1.75/ESP32-S3-Touch-AMOLED-1.75.pdf"
        "$W/CO5300_Datasheet_V0.00.pdf"
        "$W/ES7210-datasheet.pdf"
        "$W/ES8311.DS.pdf"
        "$W/ES8311.user.Guide.pdf"
        "$W/X-power-AXP2101_SWcharge_V1.0.pdf"
        "$W/QMI8658C.pdf"
        "https://www.espressif.com/sites/default/files/documentation/esp32-s3_datasheet_en.pdf"
    )
    for u in "${files[@]}"; do
        local f="resources/datasheets/$(basename "$u")"
        [ -f "$f" ] || curl -fsSL -o "$f" "$u" && echo "got: $f"
    done
}

fetch_sam() {
    # SAM's C core has no license, so it is copied in at build-prep time instead of committed.
    local src="resources/tts-src/ESP8266SAM"
    clone_at https://github.com/earlephilhower/ESP8266SAM.git "$src" bb3e2559387dc89b43cc1a6c37abaa02eb8410d1
    local dst="games/common/components/sam/upstream"
    mkdir -p "$dst"
    for f in sam.c sam.h render.c render.h reciter.c reciter.h SamData.h SamTabs.h \
             RenderTabs.h ReciterTabs.h esp8266sam_debug.c esp8266sam_debug.h; do
        cp "$src/src/$f" "$dst/$f"
    done
    echo "SAM sources copied to $dst"
}

fetch_piper() {
    # Only for the PC-side tools (acoustic test, phoneme refresh); nothing here goes on the board.
    [ -x .venv-tools/bin/python ] || python3 -m venv .venv-tools
    .venv-tools/bin/pip install -q "piper-tts==1.9.0" numpy pyserial g2p_en
    mkdir -p resources/piper
    .venv-tools/bin/python -I -m piper_tts.download_voices --download-dir resources/piper \
        en_US-libritts_r-medium en_US-lessac-medium
}

case "${1:-all}" in
    idf) fetch_idf ;;
    refs) fetch_refs ;;
    sam) fetch_sam ;;
    piper) fetch_piper ;;
    all) fetch_idf; fetch_refs; fetch_sam; fetch_piper ;;
esac

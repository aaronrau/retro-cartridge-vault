# SAM (Software Automatic Mouth) TTS. The upstream C core has no license, so it is not
# committed: tools/fetch_resources.sh copies it into upstream/ from the pinned
# earlephilhower/ESP8266SAM commit. Only our wrapper (sam_tts.c) lives in git.
set(UP "${CMAKE_CURRENT_LIST_DIR}/upstream")
if(NOT EXISTS "${UP}/sam.c")
    message(FATAL_ERROR "SAM sources missing. Run: tools/fetch_resources.sh sam")
endif()
set(SAM_UPSTREAM_SRCS "${UP}/sam.c" "${UP}/render.c" "${UP}/reciter.c" "${UP}/esp8266sam_debug.c")
idf_component_register(
    SRCS "sam_tts.c" ${SAM_UPSTREAM_SRCS}
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "upstream" "shim")
# 1980s code translated from 6502 assembly: silence its warnings, keep ours strict.
set_source_files_properties(${SAM_UPSTREAM_SRCS} PROPERTIES COMPILE_OPTIONS "-w;-O2")

# TXR 02: the LXR-02's sound engine (third_party/lxr, GPL-3.0-only), its
# sequencer ported to the Studio clock (core/), and the app around them.
file(GLOB_RECURSE LXR_SRCS "${CMAKE_CURRENT_LIST_DIR}/third_party/lxr/Src/*.c")

idf_component_register(
    SRCS
        ${LXR_SRCS}
        "core/txr_engine.c"
        "core/txr_file.c"
        "core/txr_kits.c"
        "core/txr_params.c"
        "core/txr_seq.c"
        "core/txr_tables.c"
        "core/txr_tables_data.c"
        "txr_audio.c"
        "txr_mod.c"
        "ui/txr_kitp.c"
        "ui/txr_prjp.c"
        "ui/txr_seqp.c"
        "ui/txr_sndp.c"
        "ui/txr_ui.c"
    INCLUDE_DIRS "."
    LDFRAGMENTS "linker.lf"
    PRIV_INCLUDE_DIRS "core" "ui" "port/shim" "third_party/lxr/Inc" "third_party/lxr/Inc/Soundengine"
    REQUIRES tulip_studio lvgl json
    PRIV_REQUIRES esp_rom
)

# The LXR's own sources build as they are, without our warnings: they are
# kept as close to the original as they can be.
# They (and our wrapper, which shares their headers) see double as float: the
# ESP32-S3 has no double-precision FPU (port/shim/txr_float.h).
# and may turn a division by a constant into a multiply, and fuse multiply-adds
# (not -ffast-math: the LXR checks for NaN and infinity).
set(TXR_FLOAT -include ${CMAKE_CURRENT_LIST_DIR}/port/shim/txr_float.h -fsingle-precision-constant
    -fno-math-errno -freciprocal-math -fno-signed-zeros -fno-trapping-math -ffp-contract=fast)
set_source_files_properties(${LXR_SRCS} PROPERTIES COMPILE_OPTIONS "-w;${TXR_FLOAT}")
set_source_files_properties("core/txr_engine.c" PROPERTIES COMPILE_OPTIONS "${TXR_FLOAT}")
target_compile_options(${COMPONENT_LIB} PRIVATE -O2)

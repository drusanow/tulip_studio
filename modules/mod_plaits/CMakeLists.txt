# PLAITS: Mutable Instruments' Plaits DSP (MIT, third_party/) behind a small
# C wrapper (core/pl_voice.cc).
file(GLOB_RECURSE PL_DSP "${CMAKE_CURRENT_SOURCE_DIR}/third_party/plaits/dsp/*.cc")
set(PL_THIRD
    ${PL_DSP}
    "third_party/plaits/resources.cc"
    "third_party/stmlib/dsp/units.cc"
    "third_party/stmlib/dsp/atan.cc"
    "third_party/stmlib/utils/random.cc")

idf_component_register(
    SRCS "plt_mod.c" "core/pl_patch.c" "core/pl_fx.c" "core/pl_voice.cc" ${PL_THIRD}
    INCLUDE_DIRS "." "core"
    PRIV_INCLUDE_DIRS "third_party"
    REQUIRES tulip_studio lvgl json
    PRIV_REQUIRES freertos esp_hw_support heap
)
# TEST: stmlib's portable code paths (its default ones are ARM assembly)
target_compile_definitions(${COMPONENT_LIB} PRIVATE TEST)
target_compile_options(${COMPONENT_LIB} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-O2 -std=gnu++14>)
# the vendored DSP is kept as it is upstream: don't fail the build on its warnings
set_source_files_properties(${PL_THIRD} PROPERTIES COMPILE_OPTIONS "-w")
set_source_files_properties("core/pl_voice.cc" PROPERTIES COMPILE_OPTIONS "-Wno-unused-local-typedefs")

# ENSEMBLE: the 4ms Ensemble Oscillator's DSP (BSD-2, third_party/enosc)
# behind a small C wrapper (core/en_osc.cc); the synth around it is C.
set(EN_T "third_party/enosc")
set(EN_THIRD
    "${EN_T}/src/dynamic_data.cc"
    "${EN_T}/easiglib/numtypes.cc"
    "${EN_T}/easiglib/math.cc"
    "${EN_T}/easiglib/dsp.cc"
    "${EN_T}/data.cc")

idf_component_register(
    SRCS "ens_mod.c" "core/en_synth.c" "core/en_osc.cc" ${EN_THIRD}
    INCLUDE_DIRS "." "core"
    PRIV_INCLUDE_DIRS "${EN_T}" "${EN_T}/src" "${EN_T}/easiglib"
    REQUIRES tulip_studio lvgl json
    PRIV_REQUIRES freertos esp_hw_support heap
)
target_compile_options(${COMPONENT_LIB} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-O2 -std=gnu++17>)
# the vendored DSP is kept as it is upstream: don't fail the build on its warnings
set_source_files_properties(${EN_THIRD} "core/en_osc.cc" PROPERTIES COMPILE_OPTIONS "-w")

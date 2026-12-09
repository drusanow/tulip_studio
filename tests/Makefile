# Host build of the hardware-independent engine + its tests.
#   make -C tests          build
#   make -C tests test     unit tests + parity against the Python original
ENGINE = ../modules/mod_metroseq/engine
STUDIO = ../components/tulip_studio
GX = ../modules/mod_gintonix/core
# the cJSON ESP-IDF ships (MIT), vendored so the host tests need no IDF
CJSON = vendor/cjson
GX_SRC = $(GX)/gx_seq.c $(GX)/gx_model.c $(GX)/gx_factory.c $(GX)/gx_json.c $(GX)/gx_dsp.c \
         $(GX)/gx_engine.c $(CJSON)/cJSON.c $(STUDIO)/src/tclock.c
HAL = ../components/tulip_hal
LCORE = ../launcher/main/core
CFLAGS ?= -O2 -g -Wall -Wextra -Werror -std=c11 -fsanitize=address,undefined
CFLAGS += -I$(ENGINE) -I$(HAL)/include -I$(LCORE) -I$(STUDIO)/include
SRC = $(ENGINE)/seq_engine.c $(ENGINE)/seq_model.c $(ENGINE)/seq_clock.c $(HAL)/src/touch_cal.c $(HAL)/src/touch_aim.c \
      $(STUDIO)/src/tclock.c $(STUDIO)/src/midi_parse.c
HDR = $(wildcard $(ENGINE)/*.h)

all: build/test_engine build/test_midi_touch build/test_launcher build/test_studio build/test_gx build/gx_tool build/test_sloe build/test_wavetron build/test_d9 build/test_s101 build/test_juno build/test_dx7 build/test_euclid build/test_plaits build/test_ensemble build/test_txr02 build/test_txr02_kits build/test_txr02_seq build/gamma9001.bin build/sim

build/test_engine: test_engine.c $(SRC) $(HDR) $(ENGINE)/seq_json.c
	@mkdir -p build
	$(CC) $(CFLAGS) -I$(CJSON) -o $@ test_engine.c $(SRC) $(ENGINE)/seq_json.c $(CJSON)/cJSON.c -lm

build/test_midi_touch: test_midi_touch.c $(SRC) $(HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ test_midi_touch.c $(SRC) -lm

build/test_launcher: test_launcher.c $(LCORE)/path.c $(LCORE)/appimg.c $(LCORE)/*.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ test_launcher.c $(LCORE)/path.c $(LCORE)/appimg.c

build/test_studio: test_studio.c $(STUDIO)/src/tclock.c $(STUDIO)/src/midi_parse.c $(STUDIO)/include/studio/*.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ test_studio.c $(STUDIO)/src/tclock.c $(STUDIO)/src/midi_parse.c

build/test_gx: test_gx.c $(GX_SRC) $(wildcard $(GX)/*.h)
	@mkdir -p build
	$(CC) $(CFLAGS) -I$(GX) -I$(CJSON) -o $@ test_gx.c $(GX_SRC) -lm

build/gx_tool: gx_tool.c $(GX_SRC) $(wildcard $(GX)/*.h)
	@mkdir -p build
	$(CC) $(CFLAGS) -I$(GX) -I$(CJSON) -o $@ gx_tool.c $(GX_SRC) -lm

S1 = ../modules/mod_seq101/core
build/test_s101: test_s101.c $(S1)/s1_model.c $(S1)/s1_seq.c $(wildcard $(S1)/*.h)
	@mkdir -p build
	$(CC) $(CFLAGS) -I$(S1) -I$(CJSON) -o $@ test_s101.c $(S1)/s1_model.c $(S1)/s1_seq.c $(CJSON)/cJSON.c

build/test_sloe: test_sloe.c ../modules/mod_sloe/sloe_dsp.c ../modules/mod_sloe/sloe_dsp.h
	@mkdir -p build
	$(CC) $(CFLAGS) -I../modules/mod_sloe -o $@ test_sloe.c ../modules/mod_sloe/sloe_dsp.c -lm

JN = ../modules/mod_juno/core
build/test_juno: test_juno.c $(JN)/jn_dsp.c $(JN)/jn_patch.c $(JN)/jn_presets.c $(JN)/jn_dsp.h $(JN)/jn_curves.h
	@mkdir -p build
	$(CC) $(CFLAGS) -I$(JN) -o $@ test_juno.c $(JN)/jn_dsp.c $(JN)/jn_patch.c $(JN)/jn_presets.c -lm

EU = ../modules/mod_euclid/core
build/test_euclid: test_euclid.c $(EU)/eu_model.c $(EU)/eu_model.h
	@mkdir -p build
	$(CC) $(CFLAGS) -I$(EU) -I$(CJSON) -o $@ test_euclid.c $(EU)/eu_model.c $(CJSON)/cJSON.c

DX = ../modules/mod_dx7/core
build/test_dx7: test_dx7.c $(DX)/dx_dsp.c $(DX)/dx_voice.c $(DX)/dx_presets.c $(DX)/dx_dsp.h
	@mkdir -p build
	$(CC) $(CFLAGS) -I$(DX) -o $@ test_dx7.c $(DX)/dx_dsp.c $(DX)/dx_voice.c $(DX)/dx_presets.c -lm

WT = ../modules/mod_wavetron/core
WT_SRC = $(WT)/wt_params.c $(WT)/wt_tables.c $(WT)/wt_dsp.c $(WT)/wt_fx.c $(WT)/wt_patch.c $(CJSON)/cJSON.c
build/test_wavetron: test_wavetron.c $(WT_SRC) $(wildcard $(WT)/*.h)
	@mkdir -p build
	$(CC) $(CFLAGS) -I$(WT) -I$(CJSON) -o $@ test_wavetron.c $(WT_SRC) -lm

D9 = ../modules/mod_drumster9/core
D9_SRC = $(D9)/d9_comp.c $(D9)/d9_samples.c $(D9)/d9_model.c $(D9)/d9_seq.c $(D9)/d9_dsp.c $(D9)/d9_json.c \
         $(CJSON)/cJSON.c $(STUDIO)/src/tclock.c
build/test_d9: test_d9.c $(D9_SRC) $(wildcard $(D9)/*.h)
	@mkdir -p build
	$(CC) $(CFLAGS) -I$(D9) -I$(CJSON) -o $@ test_d9.c $(D9_SRC) -lm

build/gamma9001.bin: ../tools/make_d9_samples.py ../third_party/gamma9001/manifest.json
	@mkdir -p build
	python3 ../tools/make_d9_samples.py $@

build/sim: sim.c $(SRC) $(HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ sim.c $(SRC) -lm

# PLAITS: the Plaits DSP is C++ (TEST: stmlib's portable code, not ARM assembly)
PL = ../modules/mod_plaits
PL_CC = $(shell find $(PL)/third_party/plaits/dsp -name '*.cc') $(PL)/third_party/plaits/resources.cc \
	$(PL)/third_party/stmlib/dsp/units.cc $(PL)/third_party/stmlib/dsp/atan.cc \
	$(PL)/third_party/stmlib/utils/random.cc $(PL)/core/pl_voice.cc
CXX ?= g++
build/test_plaits: test_plaits.c $(PL)/core/pl_patch.c $(PL)/core/pl_fx.c $(PL)/core/pl_patch.h $(PL)/core/pl_voice.h $(PL_CC)
	@mkdir -p build
	$(CC) $(CFLAGS) -I$(PL)/core -c test_plaits.c -o build/test_plaits.o
	$(CC) $(CFLAGS) -I$(PL)/core -c $(PL)/core/pl_patch.c -o build/pl_patch.o
	$(CC) $(CFLAGS) -I$(PL)/core -c $(PL)/core/pl_fx.c -o build/pl_fx.o
	$(CXX) -O2 -g -std=gnu++14 -DTEST -w -fsanitize=address,undefined -I$(PL)/third_party -I$(PL)/core \
		-o $@ build/test_plaits.o build/pl_patch.o build/pl_fx.o $(PL_CC) -lm

# ENSEMBLE: the Ensemble Oscillator core is C++
EN = ../modules/mod_ensemble
EN_T = $(EN)/third_party/enosc
EN_CC = $(EN)/core/en_osc.cc $(EN_T)/src/dynamic_data.cc $(EN_T)/easiglib/numtypes.cc \
	$(EN_T)/easiglib/math.cc $(EN_T)/easiglib/dsp.cc $(EN_T)/data.cc
build/test_ensemble: test_ensemble.c $(EN)/core/en_synth.c $(EN)/core/en_synth.h $(EN)/core/en_osc.h $(EN_CC)
	@mkdir -p build
	$(CC) $(CFLAGS) -I$(EN)/core -c test_ensemble.c -o build/test_ensemble.o
	$(CC) $(CFLAGS) -I$(EN)/core -c $(EN)/core/en_synth.c -o build/en_synth.o
	$(CXX) -O2 -g -std=gnu++17 -w -fsanitize=address,undefined -I$(EN_T) -I$(EN_T)/src -I$(EN_T)/easiglib \
		-I$(EN)/core -o $@ build/test_ensemble.o build/en_synth.o $(EN_CC) -lm

# TXR 02: the LXR-02 engine (GPL-3.0, third_party/lxr) with the port's shims
TX = ../modules/mod_txr02
TX_L = $(TX)/third_party/lxr
TX_SRC = $(shell find $(TX_L)/Src -name '*.c') $(TX)/core/txr_engine.c $(TX)/core/txr_tables.c $(TX)/core/txr_tables_data.c
TX_INC = -I$(TX)/port/shim -I$(TX_L)/Inc -I$(TX_L)/Inc/Soundengine -I$(TX)/core
# as on the Tulip: double is float in the engine (port/shim/txr_float.h)
TX_INC += -include $(TX)/port/shim/txr_float.h -fsingle-precision-constant \
	-fno-math-errno -freciprocal-math -fno-signed-zeros -fno-trapping-math -ffp-contract=fast
build/test_txr02: test_txr02.c $(TX_SRC) $(TX)/core/txr_engine.h $(TX)/core/txr_tables.h $(TX)/port/shim/txr_float.h
	@mkdir -p build
	$(CC) -O2 -g -std=gnu11 -w -fsanitize=address,undefined $(TX_INC) -o $@ test_txr02.c $(TX_SRC) -lz -lm

build/test_txr02_kits: test_txr02_kits.c $(TX_SRC) $(TX)/core/txr_kits.c $(TX)/core/txr_kits.h $(TX)/port/shim/txr_float.h
	@mkdir -p build
	$(CC) -O2 -g -std=gnu11 -w -fsanitize=address,undefined $(TX_INC) -o $@ test_txr02_kits.c $(TX_SRC) $(TX)/core/txr_kits.c -lz -lm

build/test_txr02_seq: test_txr02_seq.c $(TX)/core/txr_seq.c $(TX)/core/txr_seq.h $(TX)/core/txr_file.c $(TX)/core/txr_file.h
	@mkdir -p build
	$(CC) $(CFLAGS) -I$(TX)/core -o $@ test_txr02_seq.c $(TX)/core/txr_seq.c $(TX)/core/txr_file.c

test: all
	./build/test_engine
	./build/test_midi_touch
	./build/test_launcher
	./build/test_studio
	./build/test_gx
	./build/test_sloe
	./build/test_wavetron
	./build/test_d9 build/gamma9001.bin
	./build/test_s101
	./build/test_juno
	./build/test_dx7
	./build/test_euclid
	./build/test_plaits
	./build/test_ensemble
	./build/test_txr02
	./build/test_txr02_kits
	./build/test_txr02_seq
	python3 gx_parity.py
	python3 py_parity.py

clean:
	rm -rf build

.PHONY: all test clean

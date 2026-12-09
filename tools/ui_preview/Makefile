# Host render of the on-device UIs -> build/*.png (needs python3 + Pillow).
#   make -C tools/ui_preview
LVGL = ../../components/lvgl
HAL  = ../../components/tulip_hal
MS   = ../../modules/mod_metroseq
GXM  = ../../modules/mod_gintonix
SLM  = ../../modules/mod_sloe
WTM  = ../../modules/mod_wavetron
D9M  = ../../modules/mod_drumster9
S1M  = ../../modules/mod_seq101
JNM  = ../../modules/mod_juno
DXM  = ../../modules/mod_dx7
EUM  = ../../modules/mod_euclid
PLM  = ../../modules/mod_plaits
ENM  = ../../modules/mod_ensemble
TXM  = ../../modules/mod_txr02
ST   = ../../components/tulip_studio
CJ   = ../../tests/vendor/cjson
LA   = ../../launcher/main
BASE = -O1 -g -w -std=gnu11 -DLV_CONF_INCLUDE_SIMPLE -Ibuild -Istub -I$(LVGL) -I$(HAL)/include
LV_SRC := $(shell find $(LVGL)/src -name '*.c')
HAL_UI = $(HAL)/src/touch_cal.c $(HAL)/src/touch_aim.c $(HAL)/src/touchcal_ui.c harness.c

ST_SRC = studio_preview.c studio_stubs.c $(ST)/src/shell.c $(ST)/src/widgets.c $(ST)/src/studio.c $(ST)/src/patch.c $(ST)/src/io_panel.c \
         $(ST)/src/tclock.c $(wildcard $(MS)/ui/*.c) $(MS)/engine/seq_model.c $(MS)/engine/seq_json.c \
         $(wildcard $(GXM)/core/*.c) $(GXM)/gx_mod.c $(wildcard $(GXM)/ui/*.c) \
         $(SLM)/sloe_dsp.c $(SLM)/sloe_mod.c $(CJ)/cJSON.c $(HAL_UI) \
         $(wildcard $(WTM)/core/*.c) $(WTM)/wt_mod.c $(wildcard $(WTM)/ui/*.c) \
         $(wildcard $(D9M)/core/*.c) $(D9M)/d9_mod.c $(wildcard $(D9M)/ui/*.c) \
         $(wildcard $(S1M)/core/*.c) $(S1M)/s1_mod.c $(wildcard $(S1M)/ui/*.c) \
         $(wildcard $(JNM)/core/*.c) $(JNM)/jn_mod.c $(wildcard $(DXM)/core/*.c) $(DXM)/dx_mod.c \
         $(EUM)/core/eu_model.c $(EUM)/eu_mod.c $(PLM)/core/pl_patch.c $(PLM)/core/pl_fx.c $(PLM)/plt_mod.c \
         $(ENM)/core/en_synth.c $(ENM)/ens_mod.c
ST_INC = -I$(TXM) -I$(ENM) -I$(ENM)/core -I$(PLM) -I$(PLM)/core -I$(EUM) -I$(JNM) -I$(DXM) -I$(S1M) -I$(S1M)/core -I$(S1M)/ui -I$(D9M) -I$(D9M)/core -I$(D9M)/ui -I$(MS) -I$(MS)/platform -I$(GXM) -I$(GXM)/core -I$(GXM)/ui -I$(SLM) -I$(WTM) -I$(WTM)/core -I$(WTM)/ui -I$(ST)/include \
         -I$(ST)/src -I$(CJ) -DTULIP_FS_ROOT=\"files\"
LA_SRC = launcher_preview.c $(wildcard $(LA)/ui/*.c) $(wildcard $(LA)/core/*.c) $(HAL_UI)

all: build/studio_preview build/launcher_preview
	cd build && rm -f *.ppm && rm -rf files && ./studio_preview && ./launcher_preview
	python3 -c "import glob; from PIL import Image; [Image.open(p).save(p[:-4] + '.png') for p in glob.glob('build/*.ppm')]"
	rm -f build/*.ppm

../../tests/build/gamma9001.bin:
	$(MAKE) -C ../../tests build/gamma9001.bin

build/lv_conf.h: gen_lv_conf.py
	python3 gen_lv_conf.py build

build/liblvgl.a: build/lv_conf.h
	mkdir -p build/obj
	@cd build/obj && for f in $(abspath $(LV_SRC)); do \
	  echo "$$f"; done | xargs -P8 -I{} sh -c 'cc $(BASE:-I%=-I$(abspath .)/%) -c {} -o $$(echo {} | md5sum | cut -c1-16).o'
	ar rcs $@ build/obj/*.o

# PLAITS's DSP is C++
PL_CC = $(shell find $(PLM)/third_party/plaits/dsp -name '*.cc') $(PLM)/third_party/plaits/resources.cc \
	$(PLM)/third_party/stmlib/dsp/units.cc $(PLM)/third_party/stmlib/dsp/atan.cc \
	$(PLM)/third_party/stmlib/utils/random.cc $(PLM)/core/pl_voice.cc
PL_FLAGS = -O2 -std=gnu++14 -DTEST -w -I$(PLM)/third_party -I$(PLM)/core
build/libplaits.a: $(PL_CC)
	mkdir -p build/plobj
	for f in $(PL_CC); do g++ $(PL_FLAGS) -c $$f -o build/plobj/$$(basename $$f).o || exit 1; done
	ar rcs $@ build/plobj/*.o

# ENSEMBLE's oscillator core is C++
EN_T = $(ENM)/third_party/enosc
EN_CC = $(ENM)/core/en_osc.cc $(EN_T)/src/dynamic_data.cc $(EN_T)/easiglib/numtypes.cc \
	$(EN_T)/easiglib/math.cc $(EN_T)/easiglib/dsp.cc $(EN_T)/data.cc
EN_FLAGS = -O2 -std=gnu++17 -w -I$(EN_T) -I$(EN_T)/src -I$(EN_T)/easiglib -I$(ENM)/core
build/libensemble.a: $(EN_CC)
	mkdir -p build/enobj
	for f in $(EN_CC); do g++ $(EN_FLAGS) -c $$f -o build/enobj/$$(basename $$f).o || exit 1; done
	ar rcs $@ build/enobj/*.o

# TXR 02: the LXR's sources and its shims have their own include paths
TX_SRC = $(shell find $(TXM)/third_party/lxr/Src -name '*.c') $(wildcard $(TXM)/core/*.c) $(TXM)/txr_audio.c \
	$(TXM)/txr_mod.c $(wildcard $(TXM)/ui/*.c)
TX_INC = -I$(TXM) -I$(TXM)/core -I$(TXM)/ui -I$(TXM)/port/shim -I$(TXM)/third_party/lxr/Inc \
	-I$(TXM)/third_party/lxr/Inc/Soundengine -I$(ST)/include -I$(CJ) -DTULIP_FS_ROOT=\"files\"
# as on the Tulip, for the engine only (modules/mod_txr02/CMakeLists.txt)
TX_FLOAT = -include $(TXM)/port/shim/txr_float.h -fsingle-precision-constant
build/libtxr.a: build/lv_conf.h $(TX_SRC) $(TXM)/port/shim/txr_float.h
	mkdir -p build/txobj
	for f in $(TX_SRC); do case $$f in */third_party/*|*/core/txr_engine.c) X="$(TX_FLOAT)";; *) X=;; esac; \
		cc $(BASE) $(TX_INC) $$X -c $$f -o build/txobj/$$(basename $$f).o || exit 1; done
	ar rcs $@ build/txobj/*.o

build/studio_preview: build/liblvgl.a build/libplaits.a build/libensemble.a build/libtxr.a $(ST_SRC) harness.h ../../tests/build/gamma9001.bin
	mkdir -p build/stobj
	for f in $(ST_SRC); do cc $(BASE) $(ST_INC) -c $$f -o build/stobj/$$(basename $$f).o || exit 1; done
	g++ -o $@ build/stobj/*.o build/libtxr.a build/liblvgl.a build/libplaits.a build/libensemble.a -lz -lm

build/launcher_preview: build/liblvgl.a $(LA_SRC) harness.h
	cc $(BASE) -I$(LA) -I$(LA)/ui -I$(LA)/core -o $@ $(LA_SRC) build/liblvgl.a -lm

clean:
	rm -rf build

.PHONY: all clean

# MDeck Shift. Native QNX program (Diag needs native; module/guest cannot).
#
# Community CI layout: the NBTFoundry SDK checkout sits beside this
# repository as ../sdk, with the pinned toolchain installed inside it
# (make -C ../sdk toolchain installs sdk/toolchain/nbt-toolchain-1.3.0).
# Both paths can be overridden, e.g. for a local checkout elsewhere:
#   make qnx NBT_SDK_DIR=/path/to/sdk \
#            NBT_TOOLCHAIN=/path/to/nbt-toolchain-1.3.0
# Use absolute paths for overrides: the SDK sub-make runs inside the
# SDK directory. The SDK commit this release was built against is
# pinned in release/sdk.ref.
NBT_SDK_DIR ?= ../sdk
NBT_TOOLCHAIN ?= $(NBT_SDK_DIR)/toolchain/nbt-toolchain-1.3.0
NBT_SDK_BUILD_DIR := $(abspath build)/sdk
include $(NBT_SDK_DIR)/nbt-sdk.mk
CXX ?= g++
export TMPDIR := $(abspath build)
$(shell mkdir -p build)
CXXFLAGS_HOST := -O2 -std=c++11 -Wall -Wextra -Isrc
.PHONY: all test sim qnx clean
all: test sim
build/test: tests/test_core.cpp src/*.hpp
	mkdir -p build screenshots
	$(CXX) $(CXXFLAGS_HOST) -DMDECK_SIM $< -o $@ -lm
build/sim: src/sim.cpp src/*.hpp
	mkdir -p build screenshots
	$(CXX) $(CXXFLAGS_HOST) -DMDECK_SIM $< -o $@ -lm
test: build/test
	./build/test
	python3 tools/check_touch.py
sim: build/sim
	./build/sim screenshots
	python3 -c "from PIL import Image;import glob,os;[(Image.open(p).save(p[:-4]+'.png'),os.remove(p)) for p in glob.glob('screenshots/*.ppm')]"
	ls -l screenshots
FORK_VERSION := $(strip $(shell cat VERSION))
build/obj/%.o: src/%.cpp src/*.hpp VERSION
	mkdir -p build/obj
	$(NBT_QNX_CXX) $(NBT_QNX_CXXFLAGS) $(NBT_QNX_SDK_INC) $(NBT_SDK_INC) -O2 -std=c++11 -Isrc -Iglinc -DTG_VERSION='"$(FORK_VERSION)"' -c $< -o $@
# libnbt-frontend (SaveWriter) + libnbt-sdk + mixer: this app uses neither the UI kit nor the
# GLES2 shim. glinc/ carries a minimal GLES2/gl2.h so the build does
# not need the SDK's OpenGL-Registry submodule checked out.
SDK_QNX_LIBS := build/sdk/lib/libnbt-frontend-qnx.a build/sdk/lib/libnbt-audio-mixer-qnx.a build/sdk/lib/libnbt-sdk-qnx.a
$(SDK_QNX_LIBS):
	$(MAKE) --no-print-directory -C $(NBT_SDK_DIR) BUILD_DIR=$(NBT_SDK_BUILD_DIR) NBT_TOOLCHAIN=$(NBT_TOOLCHAIN) NBT_QNX_SDK_INC="-I$(NBT_SDK_DIR)/include -I$(NBT_SDK_DIR)/third_party/EGL-Registry/api -I$(NBT_SDK_DIR)/third_party/OpenGL-Registry/api -DEGL_NO_PLATFORM_SPECIFIC_TYPES" $(abspath $@)
qnx: build/mdeck-shift-qnx
build/mdeck-shift-qnx: build/obj/main.o $(SDK_QNX_LIBS)
	$(call nbt_qnx_link,$@,build/obj/main.o $(SDK_QNX_LIBS),$(NBT_SDK_QNX_LDLIBS))
	file $@; ls -l $@
	@if strings $@ | grep -qx -- '--sim' || strings $@ | grep -qx 'SIM DATA'; then \
		echo 'FAIL: sim code in car binary'; exit 1; fi
	@echo 'OK: no --sim / SIM DATA in car binary'
clean:
	rm -rf build

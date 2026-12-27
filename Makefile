CXX      := g++
WINDRES  := windres
PYTHON   := python
NPM      := npm

CXXFLAGS := -std=c++20 -O3 -Wall -Wextra -Wpedantic -Wformat=2 -Wformat-security \
            -DWIN32_LEAN_AND_MEAN -DNOMINMAX -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 \
            -D_FORTIFY_SOURCE=2 -D_GLIBCXX_ASSERTIONS -fstack-protector-strong \
            -ffunction-sections -fdata-sections -fno-ident \
            -Iinclude -Ibuild/generated

LDFLAGS  := -static -mwindows -municode -s \
            -Wl,--gc-sections -Wl,--dynamicbase -Wl,--nxcompat -Wl,--high-entropy-va \
            -Wl,--tsaware -Wl,--no-insert-timestamp

LIBS     := -luser32 -lwinmm -lws2_32 -lshell32 -lbcrypt -ladvapi32 -lgdi32

CORE_SRC := src/types.cpp src/config_store.cpp src/input_sender.cpp \
            src/macro_engine.cpp src/ipc_server.cpp src/system_tray.cpp \
            src/spam_overlay.cpp src/main.cpp
CORE_OBJ := $(patsubst src/%.cpp,build/obj/%.o,$(CORE_SRC))
RES_OBJ  := build/obj/resource.o
EMB_HDR  := build/generated/embedded_ui.h

.PHONY: all ui embed release test clean

all: release

ui:
	$(NPM) --prefix ui run build

embed: $(EMB_HDR)

$(EMB_HDR): ui/dist/index.html scripts/embed_ui.py
	$(PYTHON) scripts/embed_ui.py ui/dist $(EMB_HDR)

build/obj/%.o: src/%.cpp $(EMB_HDR)
	@powershell -NoProfile -Command "New-Item -ItemType Directory -Force -Path 'build/obj' | Out-Null"
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(RES_OBJ): resources/resource.rc resources/icon.ico include/resource.h
	@powershell -NoProfile -Command "New-Item -ItemType Directory -Force -Path 'build/obj' | Out-Null"
	$(WINDRES) -Iinclude resources/resource.rc -O coff -o $@

release: $(CORE_OBJ) $(RES_OBJ)
	$(CXX) $(CORE_OBJ) $(RES_OBJ) -o hydrax.exe $(LDFLAGS) $(LIBS)
	@powershell -NoProfile -Command "New-Item -ItemType Directory -Force -Path 'dist' | Out-Null; Copy-Item -Force 'hydrax.exe' 'dist/hydrax.exe'"

test:
	@powershell -NoProfile -Command "New-Item -ItemType Directory -Force -Path 'build/tests' | Out-Null"
	$(CXX) -std=c++20 -O2 -Wall -Wextra -DWIN32_LEAN_AND_MEAN -DNOMINMAX -Iinclude \
		tests/test_core.cpp src/types.cpp src/config_store.cpp \
		-o build/tests/test_core.exe -static
	./build/tests/test_core.exe

clean:
	@powershell -NoProfile -Command "Remove-Item -Recurse -Force -ErrorAction SilentlyContinue build, hydrax.exe, dist/hydrax.exe"

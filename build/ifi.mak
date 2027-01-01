# Optional subsystem driver. Shares the complete font-engine source inventory.
CC = toolchain\watcom\binnt\wcc386.exe
LD = toolchain\watcom\binnt\wlink.exe
ENGINE_OBJDIR = _build\ifi\obj
ENGINE_LOGDIR = _build\ifi\logs
ENGINE_LINK_RSP = _build\ifi\engine-link.rsp
ENGINE_LIB_RSP = _build\ifi\engine-lib.rsp
ENGINE_EXTRA_FLAGS = -s -zl -zls -bd -fi"src\ifi\memory.h"

ifi: .SYMBOLIC dist\efontifi.dll

!include library\font-engine\sources.mif

.BEFORE:
	@if not exist "_build\ifi\obj" mkdir "_build\ifi\obj"
	@if not exist "_build\ifi\logs" mkdir "_build\ifi\logs"
	@if not exist "dist" mkdir "dist"

_build\ifi\driver.obj: src\ifi\driver.c src\ifi\ttc_catalog.h src\ifi\ifi_contract.h src\named_instance.h
	@$(CC) -bt=os2 -bd -5r -s -zl -zls -zq -DFONT_ENGINE_BUILD -I"toolchain\watcom\h" -I"toolchain\watcom\h\os2" -I"library\font-engine" -Fo"_build\ifi\driver.obj" "src\ifi\driver.c"

_build\ifi\ttc_catalog.obj: src\ifi\ttc_catalog.c src\ifi\ifi_contract.h src\ifi\ttc_catalog.h
	@$(CC) -bt=os2 -bd -5r -s -zl -zls -zq -DFONT_ENGINE_BUILD -I"toolchain\watcom\h" -I"toolchain\watcom\h\os2" -I"library\font-engine" -Fo"_build\ifi\ttc_catalog.obj" "src\ifi\ttc_catalog.c"

_build\ifi\runtime.obj: src\ifi\runtime.c
	@$(CC) -bt=os2 -bd -5r -s -zl -zls -zq -I"toolchain\watcom\h" -I"toolchain\watcom\h\os2" -Fo"_build\ifi\runtime.obj" "src\ifi\runtime.c"

_build\ifi\streams.obj: src\ifi\streams.c
	@$(CC) -bt=os2 -bd -5r -s -zl -zls -zq -I"toolchain\watcom\h" -I"toolchain\watcom\h\os2" -Fo"_build\ifi\streams.obj" "src\ifi\streams.c"

dist\efontifi.dll: _build\ifi\driver.obj _build\ifi\ttc_catalog.obj _build\ifi\runtime.obj _build\ifi\streams.obj $(ENGINE_OBJECTS) $(ENGINE_LINK_RSP) build\efontifi.lnk
	@$(LD) @build\efontifi.lnk > "_build\ifi\link.log" 2>&1 || (type "_build\ifi\link.log" & exit /b 1)
	@echo Built dist\efontifi.dll
	@if exist "dist\efontsm.dll" call build\package.cmd

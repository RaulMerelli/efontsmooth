# Native Open Watcom build. Use build.cmd; no scripting runtime is required.
CC = toolchain\watcom\binnt\wcc386.exe
LD = toolchain\watcom\binnt\wlink.exe
AR = toolchain\watcom\binnt\wlib.exe
ENGINE_EXTRA_FLAGS = -fi"library\font-engine\port\os2\fmin_fmax.h"

all: .SYMBOLIC package

!include library\font-engine\sources.mif
!include build\adapters.mif

.BEFORE:
	@if not exist "_build\obj" mkdir "_build\obj"
	@if not exist "_build\logs" mkdir "_build\logs"
	@if not exist "dist" mkdir "dist"

dist\efontsm.dll: $(ADAPTER_OBJECTS) $(ENGINE_OBJECTS) _build\engine-link.rsp build\efontsm.lnk
	@echo Linking dist\efontsm.dll
	@$(LD) @build\efontsm.lnk > "_build\link.log" 2>&1 || (type "_build\link.log" & exit /b 1)

package: .SYMBOLIC dist\efontsm.dll
	@call build\package.cmd

engine: .SYMBOLIC dist\fontengine.lib

dist\fontengine.lib: $(ENGINE_OBJECTS) _build\engine-lib.rsp
	@echo Archiving dist\fontengine.lib
	@$(AR) -q -b -n dist\fontengine.lib @_build\engine-lib.rsp > "_build\library.log" 2>&1 || (type "_build\library.log" & exit /b 1)

responses: .SYMBOLIC _build\engine-link.rsp _build\engine-lib.rsp

clean: .SYMBOLIC
	@if exist "_build\obj\*.obj" del /q "_build\obj\*.obj"
	@if exist "_build\logs\*.log" del /q "_build\logs\*.log"
	@if exist "_build\logs\*.err" del /q "_build\logs\*.err"
	@if exist "_build\*.rsp" del /q "_build\*.rsp"
	@if exist "_build\*.map" del /q "_build\*.map"
	@if exist "_build\*.log" del /q "_build\*.log"
	@if exist "_build\hash.txt" del /q "_build\hash.txt"
	@if exist "dist\efontsm.dll" del /q "dist\efontsm.dll"
	@if exist "dist\fontengine.lib" del /q "dist\fontengine.lib"
	@if exist "_build\ifi\obj\*.obj" del /q "_build\ifi\obj\*.obj"
	@if exist "_build\ifi\logs\*.log" del /q "_build\ifi\logs\*.log"
	@if exist "_build\ifi\logs\*.err" del /q "_build\ifi\logs\*.err"
	@if exist "_build\ifi\*.obj" del /q "_build\ifi\*.obj"
	@if exist "_build\ifi\*.rsp" del /q "_build\ifi\*.rsp"
	@if exist "_build\ifi\*.map" del /q "_build\ifi\*.map"
	@if exist "_build\ifi\*.log" del /q "_build\ifi\*.log"
	@if exist "dist\efontifi.dll" del /q "dist\efontifi.dll"
	@if exist "dist\SHA256SUMS" del /q "dist\SHA256SUMS"

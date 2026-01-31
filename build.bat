@echo off

setlocal enabledelayedexpansion
pushd %~dp0

pushd "code\shaders"
for %%F in (*.vert) do (
    set "FILENAME=%%~nF"
    where /q glslc && (
        glslc "%%F" -o "!FILENAME!_vert.spv"
    )
    where /q xxd && (
        xxd -i "!FILENAME!_vert.spv" > "!FILENAME!_vert.h"
        del !FILENAME!_vert.spv
    )
)
for %%F in (*.frag) do (
    set "FILENAME=%%~nF"
    where /q glslc && (
        glslc "%%F" -o "!FILENAME!_frag.spv"
    )
    where /q xxd && (
        xxd -i "!FILENAME!_frag.spv" > "!FILENAME!_frag.h"
        del !FILENAME!_frag.spv
    )
)
popd

if not exist "build" ( mkdir "build" )
pushd "build"
set "name=magma"
set "flags=-W3 -Zi -FS -nologo"
set "output=-Fe%name%.exe"
set "incs="
set "defines=-DVOLK_VULKAN_H_PATH=\"vulkan\vulkan.h\""
set "linker=-incremental:no -debug"
set "libs=user32.lib winmm.lib"
cl %flags% %incs% %defines% %output% ..\code\win32_main.c -link %linker% %libs%
popd

popd
endlocal
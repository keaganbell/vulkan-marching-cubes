# Overview
This is a simple demo that implements the marching cubes algorithm as described in [this](https://paulbourke.net/geometry/polygonise/) post by Paul Bourke. It uses pure Vulkan on top of the Windows API. The goal was to limit dependencies and flatten out the code so that nothing is hidden behind abstractions so that the algorithm can be presented clearly and no obfuscation.

Running the program requires zero dependencies. Building the program requires just the visual studio compiler. Building the shaders requires [glslc](https://developer.nvidia.com/docs/drive/drive-os/6.0.8.1/public/drive-os-linux-sdk/common/topics/graphics_content/GLSLCShaderProgramCompiler1.html) which ships with the VulkanSDK, and [xxd](https://www.geeksforgeeks.org/linux-unix/xxd-command-in-linux/) which ships with Git in /path/to/Git/usr/bin.

## Build
You can build the program by opening a C/C++ developer environment in the Windows Terminal or just running the vcvarsall.bat setup in a cmd prompt, then calling build.bat. You can edit the path below and call it in a cmd prompt.
```cmd
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat" x64 && build.bat
```

Note: if you don't have glslc or xxd in PATH, the build script will not compile the shaders, however the shaders are precompiled as a header file, then included in the executable, so you should still be able to run the program with the provided shaders.

## Running the Program
There should be an executable in the build folder called magma.exe. Magma is the name of this rendering module.
```cmd
build\magma.exe
```

You should see a rotating sphere:
![Screenshot](Screenshot.png)

### Controls
Movement:
- WASD
- Up:    Space Bar
- Down:  Left Shift

Camera:
- Hold Right Click and Drag the Mouse
- Arrow Keys

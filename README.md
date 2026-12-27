<div align="center">

# NFS Rivals Recomp

**Need for Speed Rivals for the Xbox 360, recompiled into a native Windows program that runs at 60 fps on Vulkan**

![Windows](https://img.shields.io/badge/Windows-playable-brightgreen)
![Frame rate](https://img.shields.io/badge/frame%20rate-60%20fps-brightgreen)
![SDK](https://img.shields.io/badge/ReXGlue-v0.15.0-blue)
![License](https://img.shields.io/badge/license-MIT-blue)
![Assets](https://img.shields.io/badge/game%20files-not%20included-lightgrey)

[![Driving through Redview County](media/preview.webp)](https://github.com/punitr2007/nfsrivals-recomp/raw/main/media/gameplay.mp4)

*Recorded on a laptop with an RTX 3050. [Download the video](https://github.com/punitr2007/nfsrivals-recomp/raw/main/media/gameplay.mp4) (no sound).*

</div>

> [!IMPORTANT]
> There are **no game files and no game code** here: you need your own copy of the disc and build the program yourself.
> Unofficial fan project, not affiliated with or endorsed by Electronic Arts, Ghost Games or Criterion. "Need for Speed" is a
> trademark of Electronic Arts.

The console runs this game at 1280x704 and 30 fps, and the PC version is locked to 30 fps too. Here it draws 1920x1056 at 60 fps, with
the shadows, grass and reflections of the console and some of the settings of the PC version.

## What works

| | |
|---|---|
| Start, movies, menus, garage, map | Yes |
| Open world, races against the AI, pursuits | Yes. One race was driven from start to finish, by a test program |
| Speed | 60 fps in menus and mostly 57 to 60 while driving, with dips to about 45 in some places and after crashes (Ryzen 5 5600H, RTX 3050 Laptop with 4 GB) |
| Picture | 1920x1056. The game itself has black bars above and below, 12 lines each at that size |
| Controls | Keyboard. Gamepads are supported but not tested |
| Saving | Yes. Points and objectives are back after a restart |
| Sound | Yes, in movies, menus and races, without gaps |
| Career as a cop, photo mode, online | Not tested |

This is an early version, last tested on 27 December 2026. Reports are welcome as
[issues](https://github.com/punitr2007/nfsrivals-recomp/issues), with the log from the folder `logs` beside the program.

## Pictures

<p>
<img src="media/race.jpg" width="49%" alt="A race on a desert highway"> <img src="media/forest.jpg" width="49%" alt="A road in the forest">
<img src="media/desert.jpg" width="49%" alt="The desert in the sun"> <img src="media/night.jpg" width="49%" alt="The same road late in the evening">
</p>

## The right disc

| | |
|---|---|
| Release | USA and Europe, several languages |
| Title ID | `454109C6` |
| Media ID | `603CD4F9` |
| SHA-256 of `race.main.xex` | `37a87d75c6b7f44853d9554d18cda0a7c177dcdadb335b59aa0ee7d003a70c68` |

Other versions do not work, as the project refers to places in exactly this program. `tools\extract.ps1` checks it.

## Build

**You need:** Windows 10 or 11 (x64), Git, CMake 3.25 or newer, Ninja, LLVM/Clang 20 or newer (tested with 23), Visual Studio
Build Tools with the Windows SDK, Python 3, about 20 GB of free storage, and a graphics card with Vulkan. Each compile job takes
up to 1 GB of memory. With 16 GB, add `--parallel 6` to the build commands.

Run in a terminal where `clang` is on `PATH`, from the repository root (PowerShell):

```powershell
# 1. The SDK, with the changes for this game
git clone --recursive --branch v0.15.0 https://github.com/rexglue/rexglue-sdk.git
git -C rexglue-sdk apply "$PWD\sdk-patches\rexglue-v0.15.0-rivals.patch"
cmake -S rexglue-sdk --preset win-amd64
cmake --build rexglue-sdk/out/build/win-amd64 --config Release --target install

# 2. Your game files, 7.1 GB
powershell -ExecutionPolicy Bypass -File tools\extract.ps1 -Iso "D:\dumps\rivals.iso"

# 3. Recompile and build
$sdk = "$PWD\rexglue-sdk\out\install\win-amd64"
& "$sdk\bin\rexglue.exe" codegen project\nfs_rivals_manifest.toml
cd project
cmake --preset win-amd64 "-DCMAKE_PREFIX_PATH=$sdk"
cmake --build out/build/win-amd64 --config Release
cd ..

# 4. Play
powershell -ExecutionPolicy Bypass -File tools\run.ps1
```

The steps were run from a fresh clone on 27 December 2026 and took about 16 minutes on the laptop above. Please open an issue if one
fails.

## Play

The splash screen waits for START, which is `P`. The first drive through a place can stutter, as the graphics driver compiles its
shaders then. They are kept for the next time.

To see the open world without the tutorial, which takes a while:

```powershell
powershell -ExecutionPolicy Bypass -File tools\run.ps1 -Quick road   # on the road in about a minute
powershell -ExecutionPolicy Bypass -File tools\run.ps1 -Quick race   # and then straight into a race
```

Both press the first buttons themselves and use a career of their own in the folder `quick`, so your save is not touched.

| Action | Keys |
|---|---|
| Throttle, brake, steer | `W`, `S`, `A`, `D`, or the arrows |
| A, B, X, Y | `Space`, `Backspace`, `Q`, `E` |
| LB, RB | `C`, `V` |
| Start, Back | `P`, `Tab` |
| Skip a movie, next race, settings, frame rate | `F6`, `F7`, `F4`, `F3` |

[docs/settings.md](docs/settings.md) has all settings, also for slower machines: `gpu.vulkan.draw_percent=100` and
`rivals.better_graphics=false` cost the least.

## How it works

```mermaid
flowchart LR
  A["Your disc image"] -->|"tools/extract.ps1"| B["extracted/"]
  B -->|"rexglue codegen"| C["project/generated/ (419 C++ files)"]
  C -->|"Clang + patched ReXGlue runtime"| D["nfs_rivals.exe and three DLLs"]
```

The console's PowerPC code becomes C++ and then native code. The [ReXGlue](https://github.com/rexglue/rexglue-sdk) runtime stands in
for the console's system, sound and GPU. [project/src](project/src/) holds the parts written for this game, and the
[patch](sdk-patches/) the changes to ReXGlue's Vulkan renderer. [docs/findings.md](docs/findings.md) tells what was wrong with the
picture and the speed, and why.

## What is next

- Tiles of the picture that are dark for one frame, once or twice a minute
- Dust and stones in the shade are darker than the ground there. Whether the original has that too is not known yet
- Gamepads and the career as a cop
- The picture in the first seconds after `F7`
- A phone, after the PC

## Layout

| Path | Contents |
|---|---|
| `project/` | Manifest and the code written for this game |
| `sdk-patches/` | Changes to ReXGlue v0.15.0 |
| `tools/` | Disc extraction and start scripts |
| `docs/` | [Settings](docs/settings.md), [findings](docs/findings.md) |
| `media/` | Pictures and video |

## Credits

[ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) does the recompilation and provides the runtime. Its GPU emulation derives
from [Xenia](https://xenia.jp/). [RivalsiOS](https://github.com/ibuhs/RivalsiOS) by ibuhs recompiled this game for iOS first: the
addresses in the manifest, the need for a lock behind the interrupts and two of the engine fixes were found there.
[SDL](https://libsdl.org/) handles window, input and sound. The code and the documents here were written with the help of Claude, an
AI tool.

The same is being done for [Need for Speed: SHIFT](https://github.com/punitr2007/ProjectShift), on Android and Windows.

## License

[MIT](LICENSE) for the code and documentation in this repository. It grants no rights to the game. The patch in
[sdk-patches/](sdk-patches/) modifies the ReXGlue SDK and stays under the SDK's [BSD 3-Clause license](sdk-patches/LICENSE-ReXGlue.txt).

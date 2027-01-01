# RIDE 5 on Apple Silicon

Turns the Windows version of RIDE 5 into a native ARM64 Mac program, without Wine or Rosetta. Unofficial, and not made or endorsed by Milestone.

**No game files are in this repository.** You build it from your own copy of the game.

## What you need

- An Apple Silicon Mac with about 20 GB free, on the same disk as the game
- Your own **Windows** copy of RIDE 5, installed in a folder on this Mac. Nothing here includes or downloads the game.
- Xcode command line tools: `xcode-select --install`
- [Homebrew](https://brew.sh), then:

```sh
brew install capstone sdl2 cairo pango molten-vk vulkan-headers lld mono innoextract p7zip
```

### Your RIDE 5 folder

It is the folder with `ride5.exe` in it. If you run Steam for Windows on the Mac (for example in CrossOver), it is inside that Steam's `steamapps/common/RIDE 5`. The scripts look in `~/Games/RIDE 5` unless you give another folder.

## Build

```sh
git clone https://github.com/michaelpeterwellington/ride5-mac-recomp.git
cd ride5-mac-recomp
ride5/check.sh "/path/to/RIDE 5"     # says what is missing; changes nothing
ride5/build.sh "/path/to/RIDE 5"     # long: it converts and compiles the whole game program
ride5/play.sh
```

The result goes in `build/ride5/`, which git ignores. The build only reads your game folder, and makes its own copy of the game to run from (on the same disk that copy takes almost no extra space).

| Script | Does |
| --- | --- |
| `check.sh` | checks the Mac and the game folder |
| `build.sh` | the full build |
| `relink.sh` | after a change in `runtime/`: rebuilds only that and links again |
| `play.sh` | starts the game; saves go in `build/ride5/home`, apart from your Windows saves |

Set `JOBS=4` before `build.sh` if the Mac runs short of memory.

## Good to know

- It runs **offline only**. At the start, answer the "Milestone services" message with Continue, then Cancel. The online features and the anti-cheat are not part of this build.
- Tracks can take up to two minutes to load.
- Tested with the game program whose SHA-256 is `0ee75bedf45887205a71612176bc0080843769aec42d3cf1f8207ca1d966b23b`. Another game version may need more work.

## Settings (environment variables)

| Variable | Effect |
| --- | --- |
| `ELF64_RETINA=1` | offers the screen's full resolution in the game's video settings |
| `MTL_HUD_ENABLED=1` | Apple's FPS display |
| `ELF64_NO_VSYNC=1` | no vertical sync |
| `ELF64_SAFE_MATH=1` | strict shader maths, if you see graphics faults |
| `ELF64_STALL_LOG=1` | logs where the processor waited for the graphics chip |
| `ELF64_AUDIO_LEVEL=1` | logs sound levels once a second |
| `ELF64_CONTROL_FILE=path` | reads key presses and picture requests from a file, for testing |

## What was changed from x64-mac-recomp

- **Converter** (`tools/lift64.py`): data stored among the code is no longer converted as code, and overlapping copies of functions are avoided, so a program this large can be built.
- **Processor details** (`runtime/runtime64.c`): a complete CPUID answer.
- **C++ library** (`runtime/win32_msvcp.c`, new): the Microsoft stream classes the game uses.
- **Loading freeze** (`runtime/win32_64.c`): a thread that keeps retaking a lock can no longer starve the others, which stopped some races from loading.
- **Graphics** (`runtime/d3d11_metal.m`, `runtime/dxbc_msl.c`): correct views, copies, samplers and buffer limits, and far less waiting between processor and graphics chip.
- **Taken from x64-mac-recomp v1.1.1**: whole numbers passed exactly between shaders, several parts of a texture open at once, freeing of unused graphics objects, sound position, memory protection and waits on closed handles.
- **Windows functions**: language codes, threads, text functions and full-resolution windows.

## Please don't

Share `build/` or the finished program. Both contain the game's own code, converted. Share this repository instead.

## Credits and licence

This is a modified copy of [x64-mac-recomp](https://github.com/Zertrox123/x64-mac-recomp) by Zertrox123, based on commit `6666037`, under the [MIT licence](LICENSE). Its [original README](docs/X64-MAC-RECOMP.md) covers the other games and formats it supports. RIDE 5 is a trademark of its owner.

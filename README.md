# Rewraithed

<img src="https://i.imgur.com/VXFqWWl.png"/> 

# Description

***Rewraithed*** is a work-in-progress PC port of Soul Reaver which aspires to eventually become a Deleted Scenes rendition of the game, featuring an extra "Uncut" mode where you'll get to experience the story closer to how it was originally envisioned with all planned reavers, glyphs, forges, boss fights, and more content that was excised from the game's development cycle, including the original ending. This will be achieved via performing extensive research into the aforementioned content, and by providing a competent software development kit with a full-featured level editor capable of modifying any aspect of the game world.

While the [decompilation](https://github.com/fmil95/soul-re) that this port is based on wasn't done with AI and is in fact one of the oldest matching decomps for PSX, this project uses coding agents under an *"AI is the shield, humans are the spear"* motto. In this case, AI is used to expedite the porting and SDK development processes in order to allow more time for testing and devising strategies for reinserting cut content into the game without disrupting gameplay balance and filling any necessary gaps along the way for the stuff that remained incomplete in the early console prototypes. 

Supply your own disc dump of the US retail release or the July 14, 1999 prototype.

# Building

## Windows

- Windows
- Visual Studio 2022 with the "Desktop development with C++" workload
- CMake 3.24 or newer
- Python 3
- Git

### Steps

Clone the repository with its submodules:

```
git clone --recursive https://github.com/fmil95/rewraithed.git
```

Configure a 32-bit build:

```
cmake -S . -B build -A Win32
```

Build:

```
cmake --build build --config Release
```

You can set the config parameter above to Debug instead of Release to compile an unoptimized binary. The executables are written to the `build/<config>` path. SDL2 and OpenAL Soft are downloaded automatically during configuration.

## Linux (x86-64 with multilib)

Use a recursive checkout on a case-sensitive filesystem. The games store pointers
in 32-bit fields and require i686 execution support. Build the Qt launcher
separately with the native 64-bit compiler.

Install Git, CMake 3.24+, Ninja, Python 3, pkg-config, GCC and G++ with multilib,
32-bit glibc, curl and PipeWire development files, SDL video and OpenGL
dependencies for both architectures, native libarchive and Qt 6 (Widgets,
Network and Concurrent). The toolchain uses the Arch Linux multilib layout
(`/usr/lib32/pkgconfig`). On Arch enable multilib and install packages including
`gcc`, `lib32-gcc-libs`, `lib32-glibc`, `lib32-curl`, `lib32-pipewire`,
`lib32-libglvnd`, `lib32-libx11`, `libarchive` and `qt6-base`. Install the
32-bit graphics driver for your GPU. CMake downloads SDL2, OpenAL Soft and
pl_mpeg on first configure.

From the repository root run

```sh
git submodule update --init --recursive
cmake -S . -B build/game -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/Linux-i686.cmake"
cmake --build build/game
cmake -S . -B build/host -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_QT_LAUNCHER=ON
cmake --build build/host
cp build/host/rewraithed-launcher build/game/
mkdir -p build/game/disc
```

Place the cue sheet and matching raw image in `build/game/disc/` for Retail
or `build/game/proto/1999-07-14/` for July. Run `build/game/rewraithed-launcher`
and select the game version. Keep the directory writable for settings and saves.
The executables are `rewraithed` and `rewraithed-jly14`.

Optional MPEG-2 playback is disabled by default. To enable it, pass the same
`-DPORT_MPEG2_ROOT=/path/to/prefix` to both configurations. The prefix must
contain libmpeg2 headers under `include/` and i686 static libraries
`lib/libmpeg2.a` and `lib/libmpeg2convert.a`.

For regression tests, add `-DBUILD_TESTING=ON` to both configure commands,
rebuild and run `ctest --test-dir build/game --output-on-failure` and
`ctest --test-dir build/host --output-on-failure`. On hosts without native
i686 execution, add `-DPORT_TEST_RUNNER=qemu-i386` to the game configuration
to run the tests with QEMU user mode.

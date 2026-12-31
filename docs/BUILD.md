# Building

## MiSTer core

Quartus Prime 17.0.2 Lite or Standard. Open `core/MegaCD.qpf` and compile. The result is `output_files/MegaCD.rbf`.

The design uses about 89 % of the chip, so timing depends on the fitter seed. The seed in `MegaCD.qsf` is the one used for the release.

## MiSTer main program

```sh
git clone https://github.com/MiSTer-devel/Main_MiSTer
cd Main_MiSTer
git checkout 089b77faa044919d82669e3d4d84fb5d25480832
git apply ../MegaCDPlus/main_mister/mcdplus.patch
```

Then build it as described in the [MiSTer documentation](https://mister-devel.github.io/MkDocs_MiSTer/developer/mistercompile/).

## Emulator

```sh
cd emulator
make -f Makefile.libretro platform=win CC=gcc    # Windows, MinGW-w64
make -f Makefile.libretro platform=unix          # Linux
```

Rename the result to `megacdplus_libretro.dll` or `megacdplus_libretro.so`.

## Library

Copy `sdk/mcdplus.h` to `inc/` and `sdk/mcdplus.c` to `src/` in an SGDK project, and call `MCP_init()` once at startup.

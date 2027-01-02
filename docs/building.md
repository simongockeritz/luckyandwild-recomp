# Building by hand

`Build Lucky and Wild.bat` builds the game and starts it, `Play Lucky and Wild.exe` plays it. The build is done by
`tools\build.py`, which:

1. finds `luckywld.zip` and `namcoc68.zip` and checks every file inside them against MAME's checksums,
   copying them into `roms\`;
2. downloads [w64devkit](https://github.com/skeeto/w64devkit) (a portable GCC) into `deps\w64devkit` and SDL2
   into `deps\SDL2` the first time;
3. builds `build\rcinfo.dll` (Musashi's disassembler and cycle table, used by the recompiler);
4. runs `tools\recomp68k.py`, which writes the translated game code to `build\gen\rc_master.c` and `rc_slave.c`;
5. compiles everything into `Play Lucky and Wild.exe` (one file, no DLLs needed) and writes `build.ok`;
6. downloads `librashader.dll` and the shaders (into `shaders\slang-shaders`) if they are missing, with `--rebuild` also
   those that were changed or damaged. The checksums of the shader files are in `tools\shaders.txt`, that of librashader
   is in `tools\build.py`. Without them only the option **Shader** in the F1 menu does not work.

Options: `python tools\build.py --rebuild` (from scratch), `--no-run`, `--game=<zip>`, `--mcu=<zip>`,
`--data=<folder>` (build into another folder), `--jobs=<n>`.

## Troubleshooting

- **"Python was not found"**: install Python 3 from python.org and tick "Add python.exe to PATH".
- **A download fails**: check your connection and run it again. You can also unpack
  `w64devkit-x64-2.10.0.7z.exe` into `deps\` (giving `deps\w64devkit\bin\gcc.exe`) and
  `SDL2-devel-2.30.10-mingw.zip` as `deps\SDL2`, by hand.
- **"Shader is Off: ..." in the game**: run the build again if a file is missing. If `librashader.dll` needs something,
  install the [DirectX runtime of June 2010](https://www.microsoft.com/download/details.aspx?id=8109) or the
  [Visual C++ runtime](https://aka.ms/vs/17/release/vc_redist.x64.exe).
- **"does not match MAME's version"**: the ROM set is from a different MAME version or damaged. This build
  needs the current MAME parent set `luckywld` and `namcoc68.zip` (`c68.bin`, CRC ca64550a). The old 8 KB
  `c68.3d` inside some `luckywld.zip` files is not used.
- **Something else**: delete the `build` folder and run `Build Lucky and Wild.bat rebuild`.

## Testing the light guns without a gun

`tests/guns_test.c` feeds made-up guns and mice to the rules in `src/guns.c`. In the project folder:

    deps\w64devkit\bin\gcc.exe -Isrc tests\guns_test.c -o build\guns_test.exe
    build\guns_test.exe

It ends with the number of checks and how many of them were wrong.

## Re-recording which code runs

`tools/coverage_master.bin` and `coverage_slave.bin` mark the instruction addresses seen while playing
(addresses only, no game data). They help the recompiler find code reached through jump tables. The game
never stops on code that is missing from them (it is interpreted instead), so re-recording is optional.

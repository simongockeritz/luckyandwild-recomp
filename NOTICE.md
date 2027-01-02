# Credits and licences

This project stands on other people's work. Please keep these notices with any copy.

| Part | From | Licence |
|---|---|---|
| 68000 CPU semantics (`third_party/musashi`), used by the static recompiler as the template for each instruction, and as the fallback interpreter | Musashi by Karl Stenerud | MIT: `third_party/musashi/LICENSE.txt` (SoftFloat: `third_party/musashi/softfloat/README.txt`) |
| YM2151 FM sound chip (`third_party/ymfm`) | ymfm by Aaron Giles | BSD-3-Clause: `third_party/ymfm/LICENSE` |
| Zip reading and PNG writing (`third_party/miniz`) | miniz by Rich Geldreich and others | MIT: `third_party/miniz/LICENSE` |
| Namco System 2 hardware behaviour (video chips C123, C169, C45, C355, C116; C148; C140 sound; C68 I/O) | MAME, used as the reference for the code in `src/` | See `third_party/NOTE-mame-sources.txt`. No MAME source is included here |
| C interface of librashader (`third_party/librashader/librashader.h`) | librashader by chyyran | MIT: at the top of the file |
| Menu font (`src/font.h`) | Rasterised from DejaVu Sans Mono Bold | Bitstream Vera / DejaVu licence: `third_party/LICENSE-DejaVu-fonts.txt` |
| 6809 sound CPU and M740 I/O CPU cores, renderer, recompiler, frontend | Written for this project | BSD-3-Clause (this project's licence) |

The F1 menu with its tabs and the HDR options are modelled on those of GunRun by deaconblue5
(github.com/deaconblue5/GunRun, GPL-3.0). None of its code is used here.

The light guns and the Gun test are modelled on those of NicoEngine and LostWorldNative by snicolast
(github.com/snicolast, MIT License with Additional Terms, which do not allow compiled builds to be passed on). None of
their code is used here.

SDL2 (libsdl.org, zlib licence: `third_party/LICENSE-SDL2.txt`) and the w64devkit compiler
(github.com/skeeto/w64devkit, public domain and free licences) are not part of this project. The build
downloads them if they are missing.

librashader and the shaders for the F1 menu are not part of this repository either. The build
downloads them, unchanged and at fixed versions (`tools/build.py`, `tools/shaders.txt`), to the player's PC. The game
loads `librashader.dll` at run time, and that reads the shader files.

| Part | By | Licence |
|---|---|---|
| `librashader.dll` 0.12.0, from [librashader](https://github.com/SnowflakePowered/librashader) | chyyran | MPL-2.0 |
| The shaders below, from [slang-shaders](https://github.com/libretro/slang-shaders), commit b928704 | | as named in their files: |
| CRT Geom | cgwg, Themaister and DOLLS | GPL-2.0-or-later |
| CRT Geom Deluxe | cgwg, Themaister and DOLLS; mask patterns by hunterk | GPL-2.0-or-later; mask patterns: public domain |
| CRT Royale | TroggleMonkey; one function also cgwg | GPL-2.0-or-later; blur, gamma and helper files: MIT |
| CRT Guest | guest(r), Dr. Venom | GPL-2.0-or-later |
| CRT Lottes | Timothy Lottes | public domain |
| CRT Light (zfast-crt) | Greg Hogan (SoltanGris42) | GPL-2.0-or-later |
| CRT Newpixie | Mattias Gustavsson, adapted by hunterk | MIT or public domain |
| Scanlines (scanline-fract) | hunterk | public domain |
| Bilinear (stock) | not named | not stated |
| Sharp bilinear | Themaister | public domain |
| xBRZ | Zenju; Hyllian | GPL-3.0 with an exception for MAME; MIT |
| ScaleFX | Sp00kyFox | MIT |

## Not included, on purpose

This repository contains **no game data**: no ROMs, no code or data made from them, and no program
built from them. To use it you need your own legally obtained copy of the Lucky & Wild arcade ROM
set (`luckywld.zip`) and the Namco C68 I/O chip ROM (`namcoc68.zip`), as used by MAME.

Lucky & Wild and Namco System 2 belong to Bandai Namco. This project is unofficial and has no
connection with Bandai Namco or with MAME.

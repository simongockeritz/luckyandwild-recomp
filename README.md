# Lucky & Wild Recomp

A static recompilation of Namco's 1993 arcade game **Lucky & Wild** (Namco System 2) for Windows PC.
The game's 68000 program is translated from your own ROM into C and compiled into a native Windows
program, with resolution scaling up to 4K, true widescreen, even frame pacing on G-Sync and FreeSync displays, RetroArch Shaders, HDR, a GPU or CPU renderer, keyboard, mouse, Sinden lightgun,
controller and racing wheel support.

> **Status: playable.** The whole game has been played through in 1 player mode with a Sinden lightgun
> and with a controller. Sound and music work. See *Known limits*.

**This project contains no game data.** You need your own copy of the arcade ROM set
(`luckywld.zip`) and the Namco C68 I/O chip ROM (`namcoc68.zip`), as used by MAME. See [NOTICE.md](NOTICE.md).

## Screenshots

<p align="center"><img src="docs/screenshots/TitleScreen.png" alt="Title screen" width="560"></p>

<p align="center">
<img src="docs/screenshots/Characters.png" alt="Lucky and Wild" width="32%">
<img src="docs/screenshots/Gameplay.png" alt="City driving" width="32%">
<img src="docs/screenshots/Attract.png" alt="Desert chase" width="32%">
</p>

Screenshots of the game running in this port. Lucky & Wild and its artwork are the property of
Bandai Namco; they are shown here only to illustrate the project, which includes none of the game's data.

## What you'll need

- Windows 10 or 11
- Your `luckywld.zip` (the MAME parent set) and `namcoc68.zip` (the Namco C68 I/O chip ROM, found in a full
  MAME ROM set next to the Namco games that use it)
- [Python 3](https://www.python.org/downloads/) (tick "Add python.exe to PATH" when installing)

That's all. The C compiler ([w64devkit](https://github.com/skeeto/w64devkit), about 65 MB), SDL2 and the
[shaders](#shaders) (about 30 MB) are downloaded automatically the first time you build. No Visual Studio needed.

## Quick start

1. On [GitHub](https://github.com/simongockeritz/luckyandwild-recomp), click **Code > Download ZIP** and extract the
   zip into a folder.
2. Install [Python 3](https://www.python.org/downloads/).
3. Put `luckywld.zip` and `namcoc68.zip` in the project folder, then double-click
   **`Build Lucky and Wild.bat`**. It builds the game and starts it. After that, **`Play Lucky and Wild.exe`** plays it.

What happens:

- **Finds your ROMs.** It looks in the project folder, a `roms` folder inside it, the folder above it and
  your Downloads folder. If it can't find them, a window opens so you can pick them. Your files are only
  copied, never changed or moved, and every file is checked against MAME's checksums.
- **Downloads the compiler, SDL2 and the shaders** the first time.
- **Translates the game's code into C, builds `Play Lucky and Wild.exe` and starts it.** The first build
  takes a few minutes; later builds only redo what changed.

`Build Lucky and Wild.bat rebuild` (in a command window in the project folder) builds everything again from
scratch. If something goes wrong, the window stays open and says what to do. More in
[docs/building.md](docs/building.md).

## Controls

| | Keyboard | Mouse / light gun | Controller | Racing wheel |
|---|---|---|---|---|
| Steer | Left / Right or A / D | | Left stick or D-pad | Wheel |
| Gas | Up or W | Right button | Left trigger | Gas pedal |
| Brake | Down or S | | B or left bumper | Brake pedal |
| Aim | | Mouse / gun | Right stick | (mouse or gun) |
| Fire | Space | Left button / trigger | Right trigger | |
| Coin | 5 or C | | Back | (button of your choice) |
| Start | 1 or Enter | Middle button | Start | (button of your choice) |

Player 2 (Wild): I J K L aim, Right Ctrl fires, 2 starts, 6 inserts a coin; or a second controller, or a
second [light gun](#light-guns). Keyboard keys can be changed in `controls.ini` (created on the first run).

| Key | Does |
|---|---|
| F1 | [Options menu](#the-options-menu) |
| Alt+Enter or F11 | Borderless fullscreen on/off |
| P | Pause |
| F2 | The arcade machine's own service menu |
| F3 | Reset the game |
| F5 / F7 | Save state / load state |
| F6 | Next save state slot (Shift+F6: previous), 9 slots |
| Esc | Quit |

**Racing wheel:** F1 > Controls > **Wheel**, press Enter and follow the steps (turn the wheel, press each pedal).
Separate, combined and reversed pedals all work; **Sensitivity** adjusts the steering for 900 degree wheels.
Wheels with force feedback get a centring spring and a jolt on crashes and explosions (**Force feedback**).

**Controllers:** F1 > Controls > **Buttons**, press Enter and press the button you want for gas, brake, fire,
start and coin (triggers work too); Left on that line puts the defaults back. **Rumble** (Off, Light,
Strong) kicks on every shot and rumbles with crashes and explosions.

## Light guns

Every light gun that Windows sees as a mouse works, such as Sinden and GUN4IR. In fullscreen, one gun needs no setup: like the mouse,
it aims for Lucky. If you play in a window, pick it in the Gun test too (Enter twice, pull its trigger, Esc), or a shot beside the window
goes to Windows and not to the game.

**Two guns:** go to F1 > Controls > **Gun test** and press Enter twice, then pull Lucky's trigger first and Wild's second. From then on
each gun is its own player. The game remembers both, also after a restart or in another USB port. Only if they are of the same model and
you move both to other ports, you have to pick them again. While one of them isn't plugged in,
its player has the mouse, keyboard or controller. Two ordinary mice work as two guns as well. Left on that line of the menu forgets both.

The Gun test also shows every gun and mouse that has sent something: its name, whose it is, which buttons are pressed, and with a
numbered mark where it points.

| Button | Does |
|---|---|
| Left: the trigger | Fires |
| Right | Gas, on Lucky's gun and on a mouse |
| Middle | Start, for the player of that gun |

This game has no reload. A gun that is fired past the edge of the screen goes on firing where its crosshair was last. Set **Crosshairs**
to Hidden if you'd rather aim with the gun alone, as on a real cabinet. On the page Display, leave **Screen curve** off and don't use the
shader CRT Newpixie: both move the picture, so the gun would miss.

- **GUN4IR:** leave the gun on its default settings, also when the game runs in 4:3, and leave **Sinden border** off. If it is right in
  the middle of the screen but off at the sides, its own 4:3 mode is on. The pedal and button A are the gas, and Select is the coin. The
  Start buttons of both guns send the key 1, which is Lucky's Start. So Wild starts with button B: it sends the middle button. Two guns have
  to be set up as player 1 and player 2, or the game may mix them up.
  **This has not been tried with a real GUN4IR yet.** If you have one, please open an issue and tell how it works, with a screenshot of
  the Gun test.
- **Sinden:** turn on **Sinden border**, on the same page of the menu.

## The options menu

F1 opens it, where you left it. The options are on the pages Game, Display, Audio, Controls, System and Cheats, and next to the
list you read what the chosen one does. An option that would do nothing with your other settings is not there.

- **Keyboard:** Up/Down choose, Left/Right change, Enter for what is not a setting. Tab and Shift+Tab turn the page, F1 or Esc
  closes. Up from the first option goes to the tabs, and from there to the commands in the top row.
- **Mouse and light gun:** click a tab, an option, its arrows or a command. The wheel scrolls.
- **Controller:** Guide, or Back and Start together, opens and closes it. D-pad or left stick, A for Enter, B back, LB and RB
  turn the page.

F1 > System > **Reset all options** puts everything back to where it was at first. Saves, high scores, controller buttons, the
picked guns and the wheel's setup stay.

## Game options

- **Free play:** a credit is added for you, so Start is all you press. Joining in and continuing work too.
- **Save states:** F5 saves and F7 loads, in 9 slots (F6 picks the slot); also in the top row of the F1 menu. They're kept in
  the `states` folder.
- **Cheats:** infinite energy and infinite time, from MAME's list. They are off again at every start, and once one has been on, high
  scores are not saved until the next start.

## Picture and sound

- **Internal resolution** from 1x (288x224, the arcade's own) to 10x (2880x2240), or Auto to match your screen.
  The road, the rotating/zooming backgrounds and the scaled cars are drawn at the higher resolution rather
  than stretched.
- **Renderer:** GPU (OpenGL) or CPU. Their pictures are almost the same. At 3x, 5x, 6x, 7x, 9x and 10x about 0.5 to 1.5%
  of the pixels differ, because the two round differently, and the GPU shows a few changes, such as the countdown and
  the scores, one picture earlier.
- **Aspect ratio:** 4:3 like the arcade monitor (default), square pixels, stretch, or 16:9 widescreen, which shows
  more of the scene at the sides while you drive. Sharp or smooth scaling.
- **Shader:** draws the picture like an old arcade screen or TV, or smooths its pixels. See [Shaders](#shaders).
- **HDR:** on an HDR screen, explosions and other bright things get brighter than white. See [HDR](#hdr).
- **Frame rate:** VSync, 60, 120, 144, unlimited, or one picture per game frame for G-Sync and FreeSync
  displays. The game itself always runs at the arcade's
  60.61 frames per second; **Game speed** chooses between matching your display (smoothest) and exact arcade speed.
- Volume, mute and pause when the window is in the background.

## Shaders

F1 > Display > **Shader** draws the picture through one of these [RetroArch shaders](https://github.com/libretro/slang-shaders),
which [librashader](https://github.com/SnowflakePowered/librashader) runs. The menu says in one line what each one does.
They need OpenGL 3.3; with Shader: Off the picture is the game's own.

| Shader | What you see | Curve |
|---|---|---|
| CRT Geom | Old TV look with visible lines, a bit darker | yes |
| CRT Geom Deluxe | Like CRT Geom, with soft glow and light trails | yes |
| CRT Royale | Most detailed old TV look, bright, the heaviest one (for pictures of 768 lines or more) | yes |
| CRT Guest | Like an old arcade screen, but crisp and bright | yes |
| CRT Lottes | Old arcade screen, soft and glowing, a bit darker | yes |
| CRT Light | Thin dark lines, easy on slow graphics cards | yes |
| CRT Newpixie | Worn-out old TV, blurry, with double images (not for light guns) | yes |
| Scanlines | Sharp pixels with simple dark lines | |
| Bilinear | Soft and slightly blurry, no lines | |
| Sharp bilinear | Clean square pixels, all the same size | |
| xBRZ | Redraws jagged outlines as smooth lines, like a cartoon | |
| ScaleFX | Smooths jagged outlines, edges stay crisp | |
| Your own | Any `.slangp` in the `shaders` folder | |

- **Shader picture:** what the shader gets. It always has 224 lines, like the arcade's. *Arcade* is the game's own
  picture, 288x224 or at 16:9 384x224. *HD* is drawn at 10x and then averaged to five times as many columns
  (1440x224 or 1920x224), so outlines and distant things are finer. Bilinear, Sharp bilinear, xBRZ and ScaleFX
  always get the Arcade picture.
- **Screen curve:** flat or curved glass, for the shaders marked above. Not for light guns.
- **Your own:** put the `.slangp` and its files into `shaders` or a folder in it. It looks as its file says; Screen
  curve does not change it, so for light guns make it flat. It can build on one that is there. This
  `shaders\softer.slangp`, for example, is CRT Geom on a flat screen and with weaker lines. Save it as plain text,
  UTF-8 without BOM, as Notepad does by itself:

  ```
  #reference "slang-shaders/crt/crt-geom.slangp"
  CURVATURE = "0"
  scanline_weight = "0.5"
  ```
- **If a shader does not work:** the game says why and goes on without it. If one ends the game or hangs the graphics
  card while it loads, the next start is without it. If a file is missing, start `Build Lucky and Wild.bat` again.
  If `librashader.dll` needs something, it is the
  [DirectX runtime of June 2010](https://www.microsoft.com/download/details.aspx?id=8109) or the
  [Visual C++ runtime](https://aka.ms/vs/17/release/vc_redist.x64.exe), which not every PC has. If the message
  names `shaders\error.txt`, the details are in there.

## HDR

On an HDR screen, bright things such as explosions and muzzle flashes get brighter than white. Dark parts of the picture stay as
they are. It works with every shader, both renderers, all frame rate settings, and G-Sync or FreeSync.

To turn it on:

1. Switch HDR on in Windows: press **Windows + Alt + B**, or use Settings > System > Display.
2. In the game go to F1 > Display and set **HDR** to Subtle or Strong.
3. Set **Peak brightness** to what your screen can show. When this line is selected, the menu tells you what the
   screen says about itself. Too high a value does no harm, but the brightest parts then all look the same.

| Option | What it does | At first |
|---|---|---|
| HDR | *Subtle:* only the brightest things get brighter. *Strong:* bright things get much brighter, and the middle tones brighter too | Off |
| Peak brightness | The brightest your screen can show: Auto, or 400 to 4000 nits. Nothing gets brighter than this | Auto: 1000 nits, or what the screen says if that is less, but at least 400 |
| Paper white | How bright white is in the menu, and how bright the picture is as a whole, 80 to 600 nits. With Strong, the picture goes along only up to two thirds of the peak | 200 nits |
| Contrast | 0 to 10. More makes the dark parts darker | 5 |
| Wide colours | Stronger colours than the game had: they are read as P3 instead of sRGB | Off |

The other four are only there while HDR is not Off. Menu, texts and the Sinden border are never brighter than paper white, and
neither are the white flashes at every hit and when the windscreen breaks.

- **If HDR cannot work**, you see the normal picture, and the menu says why: it is off in Windows, the screen has no HDR, or there is
  an error. Your choice stays, and HDR comes back by itself. After errors it tries again less and less often, in the end every five
  minutes, but at once when the window comes to the front again.
- If HDR ended the game while it started, or made the graphics driver restart, it may wait until you set it to Off and on again,
  also after the next start. The menu says so then.
- It needs Windows 10 or 11 and a graphics driver that lets OpenGL and Direct3D share a picture. It was tested with an NVIDIA
  graphics card only.
- With HDR: Off the picture goes to the screen as it always did.

## How it works

- **The game's code.** Lucky & Wild runs on two Motorola 68000 CPUs. `tools/recomp68k.py` follows the program from
  its start and interrupt entry points, plus a list of addresses recorded while playing (`tools/coverage_*.bin`,
  which holds addresses only, no game data). It translates every instruction it finds (about 19,400 on the main
  CPU and 11,400 on the sub CPU) into C. Each instruction becomes its own block of C built from the Musashi 68000
  core's description of that instruction, with the opcode, registers and operands fixed as constants; branches
  become direct jumps. Anything not found ahead of time runs through the Musashi interpreter instead of crashing.
  The recompiled build was checked against the interpreter frame by frame over a 15-minute session (attract,
  1 and 2 player games, test mode): every frame's RAM, video state and CPU registers matched exactly.
- **The rest of the board** is written in C: the Namco C123 tilemaps, C169 rotate/zoom layer, C45 road
  generator, C355 sprites and C116 palette (renderer in `src/video.c`, and as an OpenGL shader in
  `src/gpu_render.c`), the 6809 sound CPU with the YM2151 (ymfm) and C140 PCM chips, and the C68 I/O
  microcontroller (an M37450) that reads the wheel, pedals and guns.
- **HDR.** OpenGL alone has no dependable way to show HDR on Windows. So it draws into a texture of 16-bit floating point numbers that it shares with
  Direct3D 11, and that shows the picture as HDR10 (`src/hdr.c`).
- **Guns.** The cabinet's guns are potentiometers. To put the crosshair exactly where your mouse or light gun
  points, the port runs the game's own calibration formula backwards. Windows' Raw Input tells several guns and mice apart
  (`src/rawgun_win.c`); whose gun is which, and what it does, is decided in `src/guns.c`.
- **Checked against MAME.** In attract mode the picture matches MAME 0.264 pixel for pixel at the frames
  compared over the first ~70 seconds, apart from a few hundred pixels of sprites in some driving scenes. After
  that the two drift apart, because the board's key chip returns random numbers.
- **Save states** restore every chip exactly: a game loaded from a state plays on identically, sound included,
  and a state saved in one session loads in another.

## What's in the project

| Folder / file | What it is |
|---|---|
| `src/` | The machine, CPUs, video, sound, input and frontend |
| `tools/recomp68k.py` | The static recompiler |
| `tools/build.py`, `Build Lucky and Wild.bat` | The build |
| `third_party/` | Musashi, ymfm, miniz, the header of librashader, and their licences |
| `tests/guns_test.c` | Tries the rules for light guns with made-up guns |
| `docs/` | Building and screenshots |

## Known limits

- Windows only for now.
- Two light guns and racing wheels were tested with simulated devices; one Sinden gun and
  controllers were tested on real hardware. GUN4IR, rumble and force feedback haven't been tried on real devices yet.
- Save states are tied to the build: after an update, older states may be refused (the game says so).
- HDR was tested on 4K monitors with a peak of about 600 nits and an NVIDIA graphics card. AMD and Intel have not been tried.
- Sprite word 7, which Lucky & Wild sets on most sprites, isn't emulated (MAME doesn't know what it does
  either; it may be sprite-versus-road priority).

## Contributing

Issues and pull requests are welcome. Please never attach ROMs or anything made from them.

## Credit & thank you

LUCKYnWILD for Lucky-and-Wild-Reloaded-HD, the rebuilt game this fork is built on, and the long reverse-engineering work behind them, this fork would not exist without it; to MAME's developers, whose documentation of the Namco System 2 hardware made this possible; Karl Stenerud
for Musashi; Aaron Giles for ymfm; chyyran for librashader; the authors of the shaders; deaconblue5 for [GunRun](https://github.com/deaconblue5/GunRun), whose menu
and HDR options were the model for the ones here; snicolast for [NicoEngine](https://github.com/snicolast/NicoEngine) and
[LostWorldNative](https://github.com/snicolast/LostWorldNative), whose light guns and Gun test were the model for the ones here; and the SDL and w64devkit projects. See [NOTICE.md](NOTICE.md).

<img width="1500" height="756" alt="LuckyandWildSunset" src="https://github.com/user-attachments/assets/def95401-5227-458b-aa40-496ae94d1a68" />


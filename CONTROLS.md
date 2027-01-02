# Lucky & Wild: controls

See the README for how to build and start the game.

## Driving (keyboard)
| Action | Keys |
|---|---|
| Steer left / right | Left / Right arrows, or A / D |
| Gas | Up arrow or W |
| Brake | Down arrow or S |

The wheel turns gradually while a key is held and re-centres when you let go. The F1 menu option "Keyboard steering" changes how fast it turns.

## Shooting
| Action | Control |
|---|---|
| Aim (Lucky, player 1) | Mouse, or a Sinden gun in mouse mode |
| Fire | Left mouse button (or Space) |
| Player 2 (Wild) aim / fire | I J K L to aim, Right Ctrl to fire, or a second Sinden gun |

The game's own crosshair is drawn exactly where the mouse points; the Windows cursor is hidden. To play like a real cabinet, set **Crosshairs** to Hidden in F1.

**Sinden guns:** in F1 options, turn on **Sinden border**. For one gun, leave Gun mode on "Mouse / one Sinden gun". For two guns, set Gun mode to "Two Sinden guns", then pull Lucky's trigger first, then Wild's, to assign them. Leave **Screen curve** off and don't use the shader CRT Newpixie: both move the picture, so the gun would miss.

## Game buttons
| Action | Key |
|---|---|
| Insert coin | 5 or C (6 = coin slot 2) |
| Start (1 player / 2 players) | 1 or Enter / 2 |
| Service / test mode on/off | F2 |
| Service coin | F4 |

## Program keys
| Key | Does |
|---|---|
| F1 | Options menu (resolution, aspect, shaders, HDR, volume, guns...) |
| Alt+Enter or F11 | Borderless fullscreen on/off |
| P | Pause |
| F3 | Reset the game |
| F5 / F7 | Save state / load state |
| F6 | Next save state slot (Shift+F6: previous) |
| Esc | Quit |

## Controller
| Action | Control |
|---|---|
| Steer | Left stick (or D-pad left/right) |
| Gas | Left trigger (analog) |
| Brake | B or left bumper |
| Aim the crosshair | Right stick |
| Fire | Right trigger (A and right bumper also fire) |
| Start / Coin | Start / Back |

F1 > **Controller buttons**: press Enter, then the button you want for gas, brake, fire, start and coin (triggers work too). Left on that line restores the defaults. **Controller rumble**: Off, Light or Strong.

A **second controller** plays Wild (player 2): right stick aims, right trigger fires, Start = 2-player start, Back = coin.

F1 options: **Controller aiming** (the stick moves the crosshair, or the stick position *is* the crosshair position) and **Controller aim speed**. Moving the mouse hands aiming back to the mouse.

## Racing wheel
1. Plug the wheel in, press F1, go to **Racing wheel** and press Enter.
2. Turn the wheel fully left and right, centre it, press Enter.
3. Leave the pedals up, press Enter.
4. Hold the gas pedal down, press Enter. Then the brake (Esc skips it).
5. Optionally press the wheel buttons you want for Start and Coin (Esc skips).

Separate, combined and reversed pedals all work. If the car turns too much or too little, change **Wheel sensitivity** in F1; for a 900-degree wheel try 2.5 to 3, or lower the rotation in the wheel's own software. Pressing Left on the Racing wheel option removes the setup. **Wheel force feedback** (Off to Strong) adds a centring spring and jolts on crashes, on wheels that support it. Aim with the mouse or a Sinden gun while you drive.

## Game options (F1)
- **Free play**: a credit is added automatically; just press Start.
- **Save state slot / Save state / Load state**: 9 slots, also on F5 / F6 / F7.

## Picture and speed options (F1)
- **Aspect ratio**: 4:3 (the default), square pixels, stretch, or 16:9 widescreen with more to see at the sides.
- **Shader**: Off (the default) or a RetroArch shader, for example the look of an old arcade screen. The line at the bottom of the menu says what it does. Any `.slangp` you put in the `shaders` folder is in the list too. Needs OpenGL. The README has more.
- **Shader picture**: Arcade (the game's own picture) or HD (five times as many columns, for finer outlines).
- **Screen curve**: flat or curved glass, for the CRT shaders. Not for light guns.
- **HDR**: Off (the default), Subtle or Strong. On an HDR screen, explosions and other bright things get brighter than white. HDR must be on in Windows too (Windows + Alt + B). While it is not Off there are four more options. The README explains them:
  - **HDR peak brightness**: the brightest your screen can show, in nits.
  - **HDR paper white**: how bright white is, in nits.
  - **HDR contrast**: 0 to 10, more makes the dark parts darker.
  - **HDR wide colours**: stronger colours than the game had.
- **Renderer**: GPU (OpenGL, the default) or CPU. Their pictures are almost the same; the README says where they differ. The GPU one takes the work off your processor.
- **Final scaling**: Sharp (nearest, the default) or Smooth.
- **Display frame rate**: VSync (your monitor's refresh, the default), 60, 120, 144, Unlimited, or Game rate (one picture per game frame, for G-Sync and FreeSync displays). This is how often the window is redrawn; the game itself always runs at the arcade's 60.61 frames per second, so higher caps mainly lower display latency.
- **Game speed**: "Match display" runs one game frame per screen refresh for the smoothest motion (on a 60 Hz screen that is 1% slower than the arcade's 60.61 Hz). "Exact arcade" keeps the original speed.

## Files it creates
- `LuckyWild.ini`: settings (also changed from the F1 menu)
- `controls.ini`: keyboard remapping (key names, up to 4 per action)
- `nvram\luckywld.nv`: the arcade board's saved settings and high scores
- `states\slot1.lws` ... `slot9.lws`: save states
- `shaders\error.txt`: why a shader did not work
- `shaders\loading.txt`: only there while a shader loads, or if the graphics driver restarted meanwhile. If it is still there at the next start, that shader stays off
- `hdr_starts.txt`: only there while HDR starts, or after the graphics driver restarted because of it. If it is there at the next start, HDR waits until you set it to Off and on again

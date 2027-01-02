# Lucky & Wild: controls

See the README for how to build and start the game.

## Driving (keyboard)
| Action | Keys |
|---|---|
| Steer left / right | Left / Right arrows, or A / D |
| Gas | Up arrow or W |
| Brake | Down arrow or S |

The wheel turns gradually while a key is held and re-centres when you let go. F1 > Controls > **Steering speed** changes how fast it turns.

## Shooting
| Action | Control |
|---|---|
| Aim (Lucky, player 1) | Mouse or light gun |
| Fire | Left mouse button, trigger (or Space) |
| Gas | Right mouse button, pedal of a light gun |
| Start | Middle mouse button |
| Player 2 (Wild) aim / fire | I J K L to aim, Right Ctrl to fire, or a second light gun |

The game's own crosshair is drawn exactly where the mouse points; the Windows cursor is hidden. To play like a real cabinet, set F1 > Controls > **Crosshairs** to Hidden.

**Light guns:** every gun that Windows sees as a mouse works. In fullscreen, one gun needs no setup; in a window, pick it too. For two guns, go to F1 > Controls > **Gun test** and press Enter twice, then pull Lucky's trigger first and Wild's second. If you have only one gun, press Esc instead of pulling Wild's. The game remembers them. Left on that line of the menu forgets both. Two ordinary mice work as well. While guns are picked, the Windows pointer stays inside the window; the menu (F1) lets it out.

On each gun, the middle button is Start for its own player. The right button is the gas, on Lucky's gun and on a mouse. Past the edge of the screen a gun goes on firing where its crosshair was last. On the page Display, leave **Screen curve** off and don't use the shader CRT Newpixie: both move the picture, so the gun would miss.

- **GUN4IR**: leave it on its default settings, also in 4:3, and leave **Sinden border** off. It has not been tried with a real one yet: see the README.
- **Sinden**: turn on **Sinden border**.

## Game buttons
| Action | Key |
|---|---|
| Insert coin | 5 or C (6 = coin slot 2) |
| Start (1 player / 2 players) | 1 or Enter / 2 |
| The machine's own service menu on/off | F2 |
| Service coin | F4 |

## Program keys
| Key | Does |
|---|---|
| F1 | Options menu |
| Alt+Enter or F11 | Borderless fullscreen on/off |
| P | Pause |
| F3 | Reset the game |
| F5 / F7 | Save state / load state |
| F6 | Next save state slot (Shift+F6: previous) |
| Esc | Quit |

## In the options menu (F1)
| | Keyboard | Mouse, light gun | Controller |
|---|---|---|---|
| Open, close | F1 (Esc closes too) | | Guide, or Back and Start together (B closes too) |
| Choose an option | Up / Down | Click it, the wheel scrolls | D-pad or left stick |
| Change it | Left / Right | Click its arrows | D-pad or left stick |
| Start a setup, the Gun test or a command | Enter | Click it (an option: twice) | A |
| Next page, page before | Tab, Shift+Tab | Click the tab | RB, LB |

Up from the first option goes to the tabs, and from there to the commands in the top row: Save state, Load state, Slot, Reset game, Quit. Their keys work in the menu as well.

## Controller
| Action | Control |
|---|---|
| Steer | Left stick (or D-pad left/right) |
| Gas | Left trigger (analog) |
| Brake | B or left bumper |
| Aim the crosshair | Right stick |
| Fire | Right trigger (A and right bumper also fire) |
| Start / Coin | Start / Back |

F1 > Controls > **Buttons**: press Enter, then the button you want for gas, brake, fire, start and coin (triggers work too). Left on that line restores the defaults. **Rumble**: Off, Light or Strong.

A **second controller** plays Wild (player 2): right stick aims, right trigger fires, Start = 2-player start, Back = coin.

Also there: **Aiming** (the stick moves the crosshair, or the stick position *is* the crosshair position) and **Aim speed**. Moving the mouse hands aiming back to the mouse.

## Racing wheel
1. Plug the wheel in, go to F1 > Controls > **Wheel** and press Enter.
2. Turn the wheel fully left and right, centre it, press Enter.
3. Leave the pedals up, press Enter.
4. Hold the gas pedal down, press Enter. Then the brake (Esc skips it).
5. Optionally press the wheel buttons you want for Start and Coin (Esc skips).

Separate, combined and reversed pedals all work. If the car turns too much or too little, change **Sensitivity** below it; for a 900-degree wheel try 2.5 to 3, or lower the rotation in the wheel's own software. Pressing Left on **Wheel** removes the setup. **Force feedback** (Off to Strong) adds a centring spring and jolts on crashes, on wheels that support it. Aim with the mouse or a Sinden gun while you drive.

## F1 > Game, and the top row
- **Free play**: a credit is added automatically; just press Start.
- **Arcade service menu**: the machine's own menu for the operator, also on F2.
- **Save state / Load state / Slot**: 9 slots, also on F5 / F7 / F6.

## F1 > Display
- **Aspect ratio**: 4:3 (the default), square pixels, stretch, or 16:9 widescreen with more to see at the sides.
- **Shader**: Off (the default) or a RetroArch shader, for example the look of an old arcade screen. The menu says what it does. Any `.slangp` you put in the `shaders` folder is in the list too. Needs OpenGL. The README has more.
- **Shader picture**: Arcade (the game's own picture) or HD (five times as many columns, for finer outlines).
- **Screen curve**: flat or curved glass, for the CRT shaders. Not for light guns.
- **HDR**: Off (the default), Subtle or Strong. On an HDR screen, explosions and other bright things get brighter than white. HDR must be on in Windows too (Windows + Alt + B). While it is not Off there are four more options. The README explains them:
  - **Peak brightness**: the brightest your screen can show, in nits, or Auto.
  - **Paper white**: how bright white is, in nits.
  - **Contrast**: 0 to 10, more makes the dark parts darker.
  - **Wide colours**: stronger colours than the game had.
- **Internal resolution**: how finely the game draws its picture, 1x to 10x or Auto. Only there while Shader is Off.
- **Final scaling**: Sharp (nearest, the default) or Smooth. Only there while Shader is Off.
- **Frame rate**: VSync (your monitor's refresh, the default), 60, 120, 144, Unlimited, or Game rate (one picture per game frame, for G-Sync and FreeSync displays). This is how often the window is redrawn; the game itself always runs at the arcade's 60.61 frames per second, so higher caps mainly lower display latency.
- **Game speed**, with VSync: "Match display" runs one game frame per screen refresh for the smoothest motion (on a 60 Hz screen that is 1% slower than the arcade's 60.61 Hz). "Exact arcade" keeps the original speed.

## F1 > System
- **Renderer**: GPU (OpenGL, the default) or CPU. Their pictures are almost the same; the README says where they differ. The GPU one takes the work off your processor.
- **Reset all options**: puts every option back to where it was at first. Saves, high scores, controller buttons, the picked guns and the wheel's setup stay.

## F1 > Cheats
They work only while you play, and are off again at every start. Once a cheat has been on, high scores are not saved until the next start.
- **Infinite energy**: you still feel every hit, but the green bar stays full.
- **Infinite time**: the clock in the mirror stands still, and the stage goes on until you catch the target.

## Files it creates
- `LuckyWild.ini`: settings (also changed from the F1 menu)
- `controls.ini`: keyboard remapping (key names, up to 4 per action)
- `nvram\luckywld.nv`: the arcade board's saved settings and high scores
- `states\slot1.lws` ... `slot9.lws`: save states
- `shaders\error.txt`: why a shader did not work
- `shaders\loading.txt`: only there while a shader loads, or if the graphics driver restarted meanwhile. If it is still there at the next start, that shader stays off
- `hdr_starts.txt`: only there while HDR starts, or after the graphics driver restarted. If it is there at the next start, HDR waits until you set it to Off and on again

# Findings

What was learnt about the game and the engine while porting it. Addresses are those of `race.main.xex` with the SHA-256
`37a87d75…`, and shaders are named by the hash of their microcode, as in ReXGlue's log.

## How the program is built up

`default.xex` only loads others: `race.splash.xex` with the splash screen, then `race.main.xex`, the Frostbite engine with the
game, and `engine.buildinfo.xex`. Each becomes a DLL. Things that had to be right:

- The engine needs `function_table_base = 0x8C000000`, or its function table covers `engine.buildinfo.xex`.
- The splash module writes to its own code (`runtime.writable_code_segments`).
- The engine turns interrupts off to protect its job lists. On a PC that needs a real lock, see
  [interrupt_lock.h](../project/src/interrupt_lock.h).
- The disc has a package with HD content that the console installs. Here the game reads it where it is.
- The engine replaces the GPU's ring buffer of the splash module. ReXGlue has to reset its positions then.

The first and the third come from [RivalsiOS](https://github.com/ibuhs/RivalsiOS), and so do the ring reset and the fix for integer
copies of 10 bit pictures in the patch.

## What the game's CPU reads of the GPU's work

This was the most important finding. The game's CPU reads some small pictures that its GPU makes. ReXGlue does not bring them to
guest memory by default, as that is slow, and the game went on with whatever was in memory. There were no shadows of the sun, no
grass, and the exposure never changed. With everything copied the game runs at 17 fps, so only the ones that are really read are
copied (`gpu.xenos.readback_list`):

| Entry | What it is | Read by |
|---|---|---|
| `37:64x22m`, `6:64x22m` | Range of the depth, and flags, for 40x22 tiles of the screen. They choose the light shader of each tile, with 0 to 3 shadow maps | `sub_88FB7350` |
| `32:32x1` | Mean brightness, for the exposure | `sub_8891F0E0` |
| `6:64x1` | The average color of the sky in one pixel, for the light of particles | `sub_889AD410` |
| `6:64x64w` | Where grass and bushes grow, 4 pictures for each cell of the ground | `sub_88961E88` |
| `A05F32461906C0B0` | Export of which lamps shine on each of the 40x22 parts of the screen | `sub_888E4E60` |

If something is missing or wrong in another recompiled game, this is worth a check. The list was found with a test build that takes
away the read access to every page of guest memory that the GPU has written, logs the function that then fails to read it, and gives the
access back.

**When fences pass.** At first every fence after such a copy waited until the GPU was done with it. As every frame has copies, the
CPU, the command processor and the GPU then worked more after each other than side by side. But only the pictures for grass are read
once. The others are read in every frame, and one that is a frame older does no harm. So only entries with a `w` hold fences now. The
same drive through the forest, three times each way, went from 55 to 59 fps on average. The price: at a hard cut of the camera, such
as in a crash, some tiles are dark for one or two frames.

## 60 frames per second

- The engine's timer has a VSync mode that measures the display and stays at half its rate, whatever its limits say.
  `-Client.VSyncEnable 0` leaves it.
- The world moves only in whole ticks of 1/60 s. `-GameTime.ClampTicks 2` lets the game run two of them in one frame, so it keeps its
  speed down to 30 fps, but then the world and the camera move twice as far in every late frame. In 4 to 14 % of the frames they
  did, and driving looked jerky at 57 fps. With 1, as on the console, every frame is one tick: no uneven steps in 5749 frames. The
  game is a little slower instead while it does not reach 60 fps.
- People closer than 30 m get a new pose after 0.02 s at the earliest (`GameAnimation.TemporalLoddingFirstDeltaTime`). That is every
  frame of the console, but only every second one at 60 fps. In between, drivers stayed where they were while their cars moved on, up to
  24 cm, so they flickered behind the windows. With 0 they do not move against the car at all.
- The game waited twice in each frame for data that shaders write to memory. Only two of these shaders write something that the CPU
  needs at once: a flag for the job system (EE8EFBD093EF7EC2), and blocks of streamed meshes and textures (F276F91C18B33658). The
  engine now does these two on the CPU.
- Direct3D waits for the GPU in a loop that rests with the instruction `db16cyc`. Recompiled code has nothing in its place, so the
  loop kept a whole processor core busy. A hook on `sub_88FE23E8` brings the rest back.

## Less work for the engine's thread

At the slowest place, the hideout, the graphics card was only 71 to 85 % busy. The limit was the one thread of the engine that turns
the console's commands into Vulkan. Samples of its call stack showed three things that did nothing useful. Without them, the same drive
went from 50 to 54 fps.

- **Memory that did not change.** `gpu.xenos.clear_memory_page_state` forgets in every frame what is already on the graphics card, so
  the engine copied and compared all 4,700 pages of a frame, 19 MB, and 96 % of them were the same. It is a net for writes that the
  engine does not see. To find out whether this game needs it, a test build compared 3,000 pages that counted as unchanged with the
  game's memory in every frame. It found a few that were wrong, all of them blocks of vertices or indices of at most 1 KB: small moves by
  F276F91C18B33658 (see above), which the engine took for signals to jobs, so its own watch never heard of them. With that corrected, 85
  million comparisons on the start grids of all 55 races found nothing any more, and the net is off.
- **A ring that ran empty.** Copies for the CPU go through a ring of 8 MB. Each time it came around, about every 14 frames, the thread
  waited until the graphics card had nothing left to do. Now it waits only for a copy that is really in the way.
- **Asking whether the GPU is done.** `vkWaitForFences` with no time to wait goes into the kernel with Nvidia's driver, and that happened
  at every copy. `vkGetFenceStatus` does not.

## Less work for the GPU

- The reflections on the cars are a cube map that the game renders and filters face by face and level by level. After each of the 36
  steps all 36 parts were loaded again. Now only those that changed are.
- Render targets had room for all of the console's video memory each, 640x4096 for a picture of 640x720. Now they have the height
  that the game uses.
- The game clears depth through a view with four samples per pixel. The old contents were copied into that view first, only to be
  cleared. The copy now leaves out what is cleared anyway.
- `gpu.vulkan.resolve_to_texture` puts finished pictures straight into the textures that show them. It now also works for a picture
  that is drawn in two halves beside each other, as this game does. That took the GPU from 83 to 63 %.

## 1.5 times the resolution

`gpu.vulkan.draw_percent` makes only render targets, and textures drawn from them, larger. Guest memory keeps the size of the
console, which costs far less than ReXGlue's own `resolution_scale`. Shaders that count pixels need care:

- Dither patterns and shaders that shrink a picture have to count the host's pixels
  (`position_use.h` in the patch follows the position through a shader and tells which kind it is).
- Pixel shaders that only write to memory have to run once for each of the game's pixels.
- Quads that copy a picture one by one start a little less than half a pixel off, or columns get lost.
- So do the two blur steps of the ambient occlusion. They write a picture of 160x352 with 4 bytes for each pixel, whose memory the game
  then reads as one of 640x352 with 1 byte. The two have their pixels in a different order in memory, so the first column of one, when it is
  missing, is squares of 8x2 pixels all over the other. They showed as small dark dashes on roads.

## Errors in the picture and their causes

| What was wrong | Cause |
|---|---|
| Smoke in dark blocks | Targets with 16 bit fixed point numbers are stored divided by 32, and that divided the alpha for blending too. The pixel shader now has a second output for the blend factor |
| No smoke at all in other tiles | A vertex shader compares a byte of a texture with 0x3333 / 65536. The console turns a byte n into (n * 257 + (n >> 7)) / 65536, a PC into n / 255 |
| The player's car blurred and noisy at speed | Motion blur leaves out pixels with alpha 0, and the third picture of the scene marks the cars with alpha 3, but the light shaders write 1 everywhere. `gpu.xenos.alpha_mask_texture` writes 0 there |
| Small dark dashes on the road, in a grid of 32 pixels | The first column of the ambient occlusion was not drawn, see above |
| Drivers flicker behind the windows | They only moved in every second frame, see 60 frames per second |
| Shade almost black | The gamma ramp of the game, made for televisions |

The first two are errors of the emulation and not of this game, so other games may have them too.

### Black dust in the shade

This one is no error of the emulation. The vertex shader of particles makes `light + sun * shadow`, and the processor writes both colors into
each vertex. The numbers there are exactly what the game's data give: in the shade of a bridge 0.007 for dust, next to a road with 0.08 to
0.13. The color of the dust is a dark brown, and the consoles cut the light of the sky to a third
(`WorldRender.SkyRadiosityConvolveScale 0.33` in the block for PS3 and Xbox 360 of `Scripts/Game.cfg`, the engine's default is 1). So dust was
black smoke in the shade, and the stones in it were black squares behind the car.

`rivals.particle_shade_light` leaves a part of the sun to particles in the shade, as real dust scatters light: `light + sun * (part + (1 - part) *
shadow)`. In the sun nothing changes, and at night nothing glows. Simply more light of the sky for all particles was tried first: white tire
smoke and clouds then shine at night.

## Functions of the game

The code for all of them is in [race_hooks.cpp](../project/src/race_hooks.cpp).

| Function | What it does |
|---|---|
| `sub_883746C0` | One turn of the main loop |
| `sub_88541CB8` | Writes the vertices of particles. At 0x88545AD0 it has the two colors of a corner |
| `sub_886E8600` | Waits until the next frame is due |
| `sub_88808CA8` | Whether a movie is over |
| `sub_88A7D318` | Puts a car at a place |
| `sub_88B1FEF8` | Reads a number of the player's statistics by its name. The progress of the tutorial is one of them |
| `sub_88B602A0` | The car of a player |
| `sub_88DD69D0` | Moves the clock of the world |
| `sub_88E17580` | Updates the launcher of a race. The grid is in its partner for the AI racers, whose class has its function table at 0x881086A8 |
| `sub_88E24960` | What the server does when a player asks for a race |
| `sub_88FD4B80` | Direct3D's Swap |

## Open

- In 6 of 11,341 recorded frames, so once or twice a minute, a group of tiles is dark for one frame, mostly those around the car. It
  happens with both rules for fences. This is not what late tile data looks
  like, as it also happens on a straight road where nothing moves on the screen, and including the values of the tiles beside each one did
  not help. In one long drive no shader was missing either.
- Dips to about 45 fps in some places in the forest and for a moment after crashes. Probably the graphics card is at its limit there: one
  run of the same drive with `gpu.vulkan.draw_percent` at 100 stayed at 59 to 61.
- For some seconds after `F7` the picture can be purple with a black sky, while the new place is still loading. It was not seen while
  driving.
- `F7` knows the 55 races, not the time trials, interceptor starts and hot pursuits.
- With ReXGlue 0.16.0 this game hangs the GPU while the world loads, or is far too bright, and it lacks what makes the game fast here.
- The Direct3D 12 driver has none of the fixes. Use Vulkan, which is the default.

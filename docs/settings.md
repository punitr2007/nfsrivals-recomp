# Settings

F4 opens the settings in the game, F3 shows the frame rate. Every setting can also be given at the start, for example
`tools\run.ps1 "--rivals.frame_rate=30"`.

## Keys

| Action | Keys |
|---|---|
| Throttle, brake | `W`, `S`, or the arrows |
| Steer | `A`, `D`, or the arrows |
| A, B, X, Y | `Space`, `Backspace`, `Q`, `E` |
| LB, RB | `C`, `V` |
| Start, Back | `P` or `Escape`, `Tab` |
| Skip the movie that plays | `F6` |
| Go to the next race of the map and start it | `F7` |

Gamepads and the keyboard play together. Gamepads have not been tested.

`F7` works in the open world. It puts the car on the grid of the next of the 55 races, from west to east, and starts the race
after 4 seconds, with the AI racers. Do not press the throttle before the road is there, or the car falls through the world until
the game puts it back. During a race it takes about 40 seconds, until the game gives up the old race: wait on the grid.

## Settings of this project

| Setting | Default | What it does |
|---|---|---|
| `rivals.frame_rate` | 60 | 60, or 30 as on the console |
| `rivals.better_graphics` | true | Some of what the PC version has, see below. `false` has the values of the console |
| `rivals.particle_shade_light` | 0.3 | Part of the sun that dust, stones and smoke get in the shade. 0 as on the console, where they are black there |
| `rivals.skip_movies` | false | Skips every movie |
| `rivals.start_in_world` | false | Loads the open world at once, without the title screen. The game loads its save on the title screen, so this always begins a new career. Use another `app.user_root` with it |
| `rivals.skip_tutorial` | false | No choice of a side and no guides, and all of the garage is open. The save does not remember this, so leave it on for that career, or the game wants the tutorial after all |
| `rivals.time_of_day` | -1 | The hour at which the clock of the world stands still. -1 lets it run |
| `rivals.first_race` | 1 | The race that `F7` starts first |
| `rivals.engine_options` | | Options for the game's engine, `-Table.Field value`. `-WorldRender.SkyRadiosityConvolveScale 1` makes all shade brighter, which the consoles cut to 0.33 |
| `rivals.script` | | Test runs with timed button presses, such as `5:start,34:a,118-200:rt` |
| `rivals.hold_file` | | Test runs: a file with the buttons that are held at the moment, for a program that plays |
| `rivals.place` | | Test runs: puts the car at a place, `X Y Z FORWARD_X FORWARD_Z`. A line `at` and such a place in the `hold_file` does the same |

Useful settings of ReXGlue, changed or added by the [patch](../sdk-patches):

| Setting | Here | What it does |
|---|---|---|
| `gpu.vulkan.draw_percent` | 150 | Size of the picture: 150 draws 1920x1056, 100 draws 1280x704 as on the console |
| `gpu.xenos.title_gamma` | false | `true` applies the game's gamma ramp, which is made for televisions and very dark on a monitor |
| `ui.fullscreen` | true | Full screen or a window |

## Options of the engine

The engine is Frostbite, and the PC version of Need for Speed Rivals has nearly the same settings with other values. What it uses
at its High and Ultra quality shows what the Xbox 360 leaves out:

| Option | Xbox 360 | PC, High and Ultra |
|---|---|---|
| `WorldRender.ShadowmapResolution` | 768 | 1408, 2048 |
| `WorldRender.ShadowmapQuality`, `ShadowmapSliceCount` | default, 3 | High, 4 |
| `WorldRender.SpotLightShadowmapEnable` | 0 | 1 |
| `WorldRender.DynamicEnvmapResolution` (reflections on cars) | 128 | 512 |
| `WorldRender.PlanarReflectionViewScale` (wet road) | 0.3 | 0.4 |
| `VisualTerrain.LodScale` | 0.5 | 1.1 |
| `WorldRender.LightLodFadeArea`, `LightLodMinArea` | 0.32, 0.16 | default |
| `Decal.SystemEnable` | 0 | 1 |

`rivals.better_graphics` sets those that work in the Xbox 360 version and keep 60 fps on the test machine: reflections of 256
pixels, a finer wet road with clouds in it, softer shadows, finer ground, and grass, decals and lamps that are visible from farther
away.

What was tried and is not in it:

| Option | What happens |
|---|---|
| `WorldRender.ShadowmapResolution` other than 768 | It writes over other video memory, and everything near is in the shade. The shadow maps have 1152 pixels anyway with `draw_percent` at 150 |
| `WorldRender.MotionBlurQuality` other than 0 | The game crashes, as the disc has no shaders for it |
| `Mesh.GlobalLodScale 2`, `WorldRender.CullScreenAreaScale 2`, `Mesh.ShadowDistanceScale 2` | 1 to 2 ms more for the processor, each, and hardly a visible difference |
| `WorldRender.SpotLightShadowmapEnable` (shadows of headlights), `Decal.SystemEnable` | Nothing, not a single pixel |
| `-level HP2` | The game stops with an error. `-Game.Level Levels/HP2/HP2` is what `rivals.start_in_world` uses |

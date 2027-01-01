# Writing a visual

A visual is a folder with a text file `visual.wgsl` in it, in WGSL, the language of graphics chips. It looks the same on macOS, Linux and Windows. Ours are in `visuals/`; a
folder's name is the visual's id, and its name on the screen when its notes give none. [Corona](../visuals/corona/visual.wgsl) is one to learn from.

```wgsl
// @shader name("Pulse") tags(animated)
// @about("A light that breathes with the bass and jumps on each kick.")
struct Params {
  // @color default(#ff8040) label("Colour")
  tint: vec3f,
}

fn shade(uv: vec2f, px: vec2f) -> vec4f {
  let r = length(aspect_uv(px));
  let light = exp(-r * (8.0 - 5.0 * sound.bass)) * (0.4 + sound.kick);
  return vec4f(srgb_to_linear(params.tint) * light, 1.0);
}
```

`shade` is asked once for every point of the picture: what light is here? `uv` goes from 0 to 1, from the top left corner. `px` is the same place in points.
`aspect_uv(px)` has 0 in the middle, up is more, and the shorter side is 1 long, so circles stay round. The fourth number of the answer is
not shown: it is yours to keep something in, from -1000 to 1000, and `before` gives it back.

To show it, drop the folder on Earshine's window. Earshine copies `visual.wgsl`, and `visual.lua` if there is one, into its own folder for visuals. Work on that copy: whenever a file is
saved there, the picture follows.

## What it gives back

Light, not the numbers of a screen: half as much light is 0.5. More than 1 is allowed, and is wanted for things that glow. The last step brings it to the screen: up to 0.6 stays
as it is, brighter gets softer and softer, and what is far too bright turns white. It also adds grain too fine to see, so that dark skies have no stripes. A visual does neither itself.

Colours from settings, and colours written as `vec3f(1.0, 0.5, 0.2)` after a colour picker, are numbers of a screen: put them through `srgb_to_linear`.

## What it hears

All of it belongs to the moment at which the picture is seen. Numbers go from 0 to 1 where nothing else is said.

| Name | What |
|---|---|
| `sound.loud` | loudness, compared with the song's own loudest parts |
| `sound.bass` `sound.mid` `sound.treble` | the low, middle and high parts |
| `sound.drums` `sound.melody` | what is struck, and what sings on |
| `sound.kick` `sound.snare` `sound.hat` | 1 when one is hit, then down to 0 within 0.3 s |
| `sound.kick_since` `sound.snare_since` `sound.hat_since` | seconds since the last one |
| `sound.kick_count` | how many kicks so far: for "every fourth one is different" |
| `sound.beat` | where in the beat we are: 0 on the beat, almost 1 just before the next |
| `sound.bpm` `sound.sure` | beats a minute, and how sure that is. At 0.3 there is a beat, until it falls below 0.15. Without one `beat` and `bpm` are 0 |
| `band(x)` | how loud a pitch is: 0 is the lowest, 1 the highest |
| `band_past(x, seconds)` | the same, up to 2.5 seconds ago |
| `wave_left(x)` `wave_right(x)` | the wave itself, -1 to 1: 21 ms in 512 steps, `x` from 0 to 1. It starts at the same place of each swing, so a steady note stands still |

## Time

| Name | What |
|---|---|
| `frame.time` | seconds since the visual began. It goes on evenly, also when the song jumps |
| `before(uv)` | the picture before this one, as it was given back: for trails. For the first picture it is all 0, whatever was shown before |
| `since_before()` | how many seconds lie between that picture and this one: for what moves on from picture to picture |
| `fade(seconds)` | what to multiply `before` by, so that a tenth is left after so many seconds |

Never count pictures. Screens show 30 to 240 a second, and a busy computer leaves some out. `before(uv) * fade(0.5)` is right on all of them; `before(uv) * 0.95` is not.

`frame.resolution` is the picture's size in points, `frame.dpr` how many of them make one point of the window.

## Settings

Notes in front of a field of `Params` make it a setting: `@range(0, 2) step(0.01) default(1)`, `@color default(#ff8040)`, `@bool default(true)`, `@enum(soft, hard) default(soft)`,
`@angle`, `@xy`, `@int`. `label("...")` gives it a name, `hint("...")` explains it, `@folder("...")` groups what follows. A visual without settings needs no `Params`.

Ready-made functions, such as `fbm`, `gnoise`, `hash22`, `mix_oklab` and `rot2`, come from Blood's `shader` package. Names that end in `_` are ours: do not use them.

## Scripts

A shader knows nothing of the picture before but what `before` shows. For things that move by themselves, count, or remember, put a `visual.lua` beside the `visual.wgsl`.
It is Lua 5.1 with one function, `picture(now)`, which Earshine asks before every picture. What it gives back, the shader reads:

```lua
local x, speed = 0, 0

function picture(now)
  if now.kick > 0.9 then speed = 1.5 end
  speed = speed * 0.2 ^ now.since          -- a fifth of it is left after a second
  x = (x + speed * now.since) % 1
  return { x }
end
```

```wgsl
fn shade(uv: vec2f, px: vec2f) -> vec4f {
  return vec4f(exp(-40.0 * abs(uv.x - script(0))));
}
```

| In the script | What |
|---|---|
| `now.bass`, `now.kick`, `now.kick_count`, … | everything that is called `sound.…` in the shader, with the same numbers |
| `now.time` | seconds since the visual began |
| `now.since` | seconds since the picture before, 0 for the first one. Multiply what moves by it: screens show 30 to 240 pictures a second |
| `now.calm` | `true` when Calm is on |
| `now.settings.speed` | a setting: a number, `true` or `false`, or a list of numbers for a colour (red, green, blue from 0 to 1) or a place. One of several choices is its number, from 0 |

| In the shader | What |
|---|---|
| `script(i)` | the number at that place of the list, from 0: Lua's `{ a, b }` is `script(0)` and `script(1)`. What is missing, or is no number, is 0 |
| `script_size()` | how many numbers came, at most 1024 |

What stands outside of `picture` runs once, when the visual begins or its file changes. Lua's `math`, `string`, `table` and `bit` are there. Files, other programs and the internet are not.
`math.random` gives the same numbers every time a visual begins. What you `print` is in the report of `earshine --report`.

A script has 100,000 steps for each of its first 60 pictures, which are tried before it is shown, and 200,000 for each one after that. That is enough to move 500 things,
or to sort 300 and add up 9,000 numbers. What needs more, or more than 8 MB, is ended, and so is the visual. `local sin = math.sin` at the top makes loops cheaper.

## Flashes

Some people get seizures from flashing light. So for every visual, and without a switch:

- Brightness rises by more than a tenth of white at most three times in any second. The same goes for red. A fourth rise is held back until its second is over.
- The beat of nearly all music stays below that, and is not touched.

This looks at the whole picture, and at each of twelve parts of it: four beside each other, three high. If one of them flashes too often, the whole picture is held back.
Lights that are small in their part may flicker as they like.

With **Calm** on, a hit takes 0.15 s to come up, and the whole picture never gets more than a tenth brighter within a third of a second.

## Speed

A picture may take the graphics chip 60% of the time until the next one: 10 ms at 60 pictures a second. A visual that needs more gets a smaller picture, down to about a third of
each side, and Earshine enlarges it. If even that takes longer than two pictures, the visual is stopped, and the player says so. So `frame.resolution` can change at any time.

Screens faster than 120 pictures a second get every second one. `earshine --report` says how long a picture takes and what was decided.

## When something is wrong

Earshine names the line of your file: "Line 7: this ( is never closed". A picture that is not a number somewhere (0 divided by 0, the root of something below 0) is black there.
A loop may not go round more than 256 times altogether for one point.

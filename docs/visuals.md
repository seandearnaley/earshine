# Writing a visual

A visual is a folder with a text file `visual.wgsl` in it, in WGSL, the language of graphics chips. It looks the same on macOS, Linux and Windows.

## The first one

Make a folder `Pulse` in Earshine's folder for visuals, and in it a file `visual.wgsl` with this text:

```wgsl
// @shader name("Pulse")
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

A moment later Earshine says "Pulse is here. Press X." Press X, and play something. Then change a number in the file and save it: the picture follows within a second, and
the music plays on.

| System | Earshine's folder for visuals |
|---|---|
| macOS | `~/Library/Application Support/Earshine/visuals` (in the Finder: Go, Go to Folder…) |
| Linux | `~/.local/state/earshine/visuals` |
| Windows | `%APPDATA%\Earshine\visuals` |

Earshine makes it when it starts for the first time. Two other ways:

- Write the visual anywhere, and drop its folder, or a single `.wgsl` file, on Earshine's window. Earshine **copies** `visual.wgsl`, and `visual.lua` if there is one, into its own
  folder. From then on work on that copy.
- `earshine --try-visual FOLDER` tries one without opening a window, and without showing it: it says `fine`, or what is wrong. What it goes through is under [The trial](#the-trial).

To give a visual to someone else, send them its folder. To remove one, delete its folder. The folder's name is the visual's id: one with the same name as one of ours (`beam`,
`corona`) takes its place for as long as it is there, so you can copy ours and change it.

## How a picture is made

`shade` is asked once for every point of the picture, many times a second: what light is here?

- `uv` goes from 0 to 1, from the top left corner. `px` is the same place in points of the picture.
- `aspect_uv(px)` has 0 in the middle, **up is more**, and the shorter side goes from -0.5 to 0.5, so circles stay round.
- The answer is light: red, green, blue. **Half as much light is 0.5**, which is not how the numbers of a screen or a colour picker work. Put those through `srgb_to_linear`.
- More than 1 is allowed, and is wanted for things that glow. Up to 0.6 stays as it is, brighter gets softer and softer, and what is far too bright turns white. Earshine does that, and
  adds grain too fine to see so that dark skies have no stripes. A visual does neither itself.
- The fourth number is not shown. It is yours to keep something in, from -1000 to 1000, and `before` gives it back with the next picture.

The notes at the top, `@shader name("...")` and `@about("...")`, give the visual its name and one sentence about it. Without them it is called after its folder.

## What it hears

All of it belongs to the moment at which the picture is seen. Numbers go from 0 to 1 where nothing else is said.
In our test songs `loud`, `bass` and `mid` are mostly between 0.5 and 0.7 and reach 1, `treble` is between 0.1 and 0.4, `melody` above 0.75, one `band` about 0.4 and the loudest of them 0.9.

| Name | What |
|---|---|
| `sound.loud` | loudness, compared with the song's own loudest parts |
| `sound.bass` `sound.mid` `sound.treble` | the low, middle and high parts |
| `sound.drums` `sound.melody` | what is struck, and what sings on |
| `sound.kick` `sound.snare` `sound.hat` | 1 when one is hit, then down to 0 within 0.3 s |
| `sound.kick_since` `sound.snare_since` `sound.hat_since` | seconds since the last one; 3,600 or more when there was none yet |
| `sound.kick_count` | how many kicks so far in this song: for "every fourth one is different". Snares and hats have no count |
| `sound.beat` | where in the beat we are: 0 on the beat, almost 1 just before the next |
| `sound.bpm` `sound.sure` | beats a minute, and how sure that is. At 0.3 there is a beat, until it falls below 0.15. Without one `beat` and `bpm` are 0 |
| `band(x)` | how loud a pitch is: `x` 0 is 40 Hz, 1 is 16,000 Hz, and every octave is equally wide. 0.5 is 800 Hz |
| `band_past(x, seconds)` | the same, up to 2.5 seconds ago. More counts as 2.5 |
| `wave_left(x)` `wave_right(x)` | the wave itself, -1 to 1: 21 ms in 512 steps, `x` from 0 to 1. It starts at the same place of each swing, so a steady note stands still |

The calls take and give `f32`.

There is not always a beat, or a drum. A visual that also uses `loud`, `bass` or `melody` has something to show for a quiet piano, too.

## Time

| Name | What |
|---|---|
| `frame.time` | seconds since the visual began. It goes on evenly, also when the song jumps |
| `before(uv)` | the picture before this one, as it was given back: for trails. It is smooth between two points, and goes on as it is at the edge. For the first picture it is all 0 |
| `since_before()` | how many seconds lie between that picture and this one: for what moves on from picture to picture |
| `fade(seconds)` | what to multiply `before` by, so that a tenth is left after so many seconds |
| `frame.resolution` | the picture's size in points, a `vec2f`. It can change at any time |
| `frame.dpr` | how many of them make one point of the window |

For a trail that drifts, ask `before` a little beside: `uv + vec2f(x, -y) * min(frame.resolution.x, frame.resolution.y) / frame.resolution` is the place `x` to the right and `y` up, measured
as `aspect_uv` does.

Never count pictures. Screens show 30 to 240 a second, and a busy computer leaves some out. `before(uv) * fade(0.5)` is right on all of them; `before(uv) * 0.95` is not.

```wgsl
// @shader name("Comet")
// @about("A light goes around and leaves a trail. It is larger when the song is loud.")
fn shade(uv: vec2f, px: vec2f) -> vec4f {
  let p = aspect_uv(px);
  let turn = frame.time * 1.5;
  let here = 0.3 * vec2f(cos(turn), sin(turn));
  let light = vec3f(0.3, 0.7, 1.0) * smoothstep(0.03 + 0.05 * sound.loud, 0.0, distance(p, here));
  return vec4f(max(light, before(uv).rgb * fade(0.8)), 1.0);
}
```

## Settings

Every field of a `struct Params` is a setting, and the shader reads it as `params.` and its name. The notes in front of it say what it is:

```wgsl
struct Params {
  // @folder("Shape")
  // @range(1, 12) default(5) label("Petals")
  petals: i32,
  // @range(0.1, 1) step(0.01) default(0.5) hint("How far it reaches")
  reach: f32,
  // @angle default(0.5)
  turn: f32,
  // @xy range(0, 1) default(0.5, 0.5) hint("Where its middle is")
  middle: vec2f,
  // @folder("Light")
  // @color default(#40c0ff)
  tint: vec3f,
  // @bool default(true) label("Jump on kicks")
  jump: u32,
  // @enum(soft, hard) default(soft)
  edge: u32,
}

fn shade(uv: vec2f, px: vec2f) -> vec4f {
  let p = rot2(aspect_uv(px) - (params.middle - 0.5) * vec2f(1.0, -1.0), params.turn + frame.time * 0.1);
  var far = params.reach * (0.5 + 0.5 * cos(atan2(p.y, p.x) * f32(params.petals)));
  if (params.jump != 0u) { far *= 1.0 + 0.4 * sound.kick; }
  let edge = select(0.02, 0.2, params.edge == 0u);
  return vec4f(srgb_to_linear(params.tint) * smoothstep(far, far - edge, length(p)) * (0.3 + sound.loud), 1.0);
}
```

| Note | The field | What |
|---|---|---|
| `@range(0, 2) step(0.01) default(1)` | `f32` | a number from 0 to 2 |
| `@range(1, 12) default(5)` | `i32`, `u32` | a whole number |
| `@angle default(0.5)` | `f32` | a direction, from 0 to 6.283. People see degrees. With `vec2f(cos(a), sin(a))` and `aspect_uv`, 0 is to the right, and more turns against the clock. `rot2` goes the other way |
| `@color default(#ff8040)` | `vec3f`, `vec4f` | a colour, as a colour picker has it: put it through `srgb_to_linear` |
| `@bool default(true)` | `u32` | on or off. In the shader: `params.jump != 0u` |
| `@enum(soft, hard) default(soft)` | `u32` | one of several words, short ones without spaces. In the shader it is a number: 0 is the first |
| `@xy range(0, 1) default(0.5, 0.5)` | `vec2f` | a place |
| `@vec range(0, 1) default(1, 0, 0)` | `vec2f`, `vec3f`, `vec4f` | several numbers that belong together |

These go with any of them: `label("...")` is its name on the screen, `hint("...")` explains it, `@folder("...")` starts a group that the fields after it belong to as well. Without notes Earshine guesses from the
field's type and name. T shows them all below the picture, each with its control, and the picture follows at once. What someone sets is kept, for each visual. Change a setting's name, and it starts at its default again.

## Ready-made functions

These are there in every visual, and you can write functions and `const` of your own. `p` and `size` are a `vec2f`, `q` and all colours a `vec3f`, everything else is `f32` unless it says otherwise. `PI` and `TAU` are there as well, and all of WGSL's own functions.

| Call | What |
|---|---|
| `gnoise(p)` `gnoise3(q)` | soft noise, about -0.7 to 0.7. Give the second one the time as its third number, and it flows |
| `fbm(p, 4)` | the same in several sizes at once, like clouds: 4 of them here (an `i32`). About -1 to 1 |
| `vnoise(p)` | simpler noise, 0 to 1 |
| `hash11(x)` `hash12(p)` `hash13(q)` | one number from 0 to 1 that looks like chance, always the same for the same place |
| `hash22(p)` `hash32(p)` `hash33(q)` | two or three such numbers |
| `rot2(p, angle)` | `p` turned around 0. With `rot2(aspect_uv(px), a)`, what you draw turns with the clock; with `-a` against it |
| `sd_round_box(p, size, round)` | how far `p` is from a box with round corners around 0, `size` is half its width and height, with the corners; less than 0 inside |
| `srgb_to_linear(colour)` `linear_to_srgb(colour)` | from the numbers of a screen to light, and back |
| `mix_oklab(colour, other, t)` | between two colours of a colour picker, without grey in the middle. It gives numbers of a screen again, sometimes a little below 0 or above 1 |
| `palette(t, colour, other, colour, other)` | a round of colours, after Inigo Quilez: first + second * cos(TAU * (third * t + fourth)) |
| `luma(colour)` | how bright a colour is |

Names that end in `_` are Earshine's: do not use them.

## Scripts

A shader knows nothing of the picture before but what `before` shows. For things that move by themselves, count, or remember, put a file `visual.lua` beside the `visual.wgsl`.
It is Lua 5.1 with one function, `picture(now)`, which Earshine asks before every picture. It gives back a list of numbers, and the shader reads them with `script`:

```lua
local x, speed, kicks = 0, 0, 0

function picture(now)
  if now.kick_count ~= kicks and now.kick_since < 0.3 then speed = 1.5 end   -- once for each kick, see below
  kicks = now.kick_count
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

What stands outside of `picture` runs once: when the visual is shown, or one of its files changes. A new song, a jump or another setting does not start it again. While the music is paused,
`picture` is not asked. Lua's `math`, `string`, `table` and `bit` are there. Files, other programs and the internet are not.
`math.random` gives the same numbers every time a visual begins. What you `print` is in the report of `earshine --report`.

### Scripts in Lua

| Name | What |
|---|---|
| `now.bass` `now.kick` `now.kick_count` | everything that is called `sound.…` in the shader, with the same numbers |
| `now.time` | seconds since the visual began |
| `now.since` | seconds since the picture before, 0 for the first one. Multiply what moves by it. It is long when the computer was busy: `math.min(now.since, 0.05)` keeps things from jumping |
| `now.wide` `now.high` | the picture's shape: the shorter side is 1, the other more. 1.78 and 1 on most screens, 4.7 and 1 in the strip above the list |
| `now.calm` | `true` when Calm is on |
| `now.settings.speed` | the setting called `speed`: a number, `true` or `false`, or a list of numbers for a colour (red, green, blue from 0 to 1) or a place. One of several words is its number, from 0 |

To do something **once** for each hit, compare with the picture before: `now.kick > 0.9` is true for several pictures in a row.

```lua
local kicks, snare, beat = 0, 0, 0

function picture(now)
  local out = { 0, 0, 0 }
  if now.kick_count ~= kicks and now.kick_since < 0.3 then out[1] = 1 end
  if now.snare_since < snare and now.snare_since < 0.3 then out[2] = 1 end     -- hats the same way
  if now.beat < beat and now.bpm > 0 then out[3] = 1 end
  kicks, snare, beat = now.kick_count, now.snare_since, now.beat
  return out
end
```

`~=` and not `>`, because the count begins again with a new song and goes back with a jump. `now.kick_since < 0.3`, because without it those would be taken for a kick, and so would the moment
in which the visual is shown.

Things that fly, meet or bounce need places in which a distance is the same in every direction. Calculate as `aspect_uv` does: 0 in the middle, up is more, from `-now.wide / 2` to `now.wide / 2` and from
`-now.high / 2` to `now.high / 2`. Then compare with `aspect_uv(px)` in the shader, and circles are round and angles right in every window. The shape changes when the window does, and may be a narrow
strip: look at `now.wide` for every picture.

A script does not get `band` or the waves, and nothing of what the shader calculates.

### Scripts in the shader

| Call | What |
|---|---|
| `script(i)` | the number (`i` is an `i32`) at that place of the list, from 0: Lua's `{ a, b }` is `script(0)` and `script(1)`. What is missing, or is no number, is 0 |
| `script_size()` | how many numbers came, an `i32`. A loop may end there |

Lists in the list are not followed: put the numbers of several things one after the other, `{ x1, y1, x2, y2 }`.

## Flashes

Some people get seizures from flashing light. So for every visual, and without a switch:

- Brightness, as light and on average, rises by more than a tenth of white at most three times in any second. The same goes for red. A fourth rise is held back until its second is over.
- The beat of nearly all music stays below that, and is not touched.

This counts every point of the picture. It looks at the whole, and at each of twelve parts of it: four beside each other, three high. If one of them flashes too often, the whole picture is held back.
Lights that are small in their part may flicker as they like.

**Calm** is a key of Earshine, C, for people who want it quiet. It is on from the start where the system is set to less motion. Then `sound.kick` and the like take 0.15 s to come up, and the
whole picture never gets more than a tenth brighter within a third of a second. The counts and `kick_since` stay as they are. A visual need not do anything for it, but its script may, with `now.calm`.

## The trial

A mistake in a visual must not disturb the music. So each visual that is not ours is first tried in a process of its own, when it is shown for the first time or its file changed. That takes less
than half a second, and `--try-visual` does the same. It goes through

- a second with everything in it: kicks, snares, hats, a beat, all pitches;
- for the script, six seconds with a melody and no drums, ten pictures in each, and then single moments up to 17 minutes later;
- for the shader, small pictures at the beginning and up to 17 minutes later, loud and silent.

All with the settings at their defaults: to try others, change the defaults in a copy. `fine` means that nothing went wrong in any of it, and that its speed is bearable. How it looks, only you can say.

To look inside a script, write `error("x is " .. x)` where you want to know it. `--try-visual` shows that sentence, and the line.

## Limits

| What | At most |
|---|---|
| `visual.wgsl`, and `visual.lua` | 64 KB each |
| rounds of all loops together, for one point | 256. Outer and inner rounds count, and one for each size in every `fbm`: 50 rounds with an `fbm(p, 4)` in each are all there is. What wants more ends there |
| steps of one point, when every call is written out | 60,000. That is far away: Corona, a rich one of ours, has about 11,000 |
| signs that calculate in one statement | 200 |
| places in an `array` | 1,024, and the size is one number or a `const` |
| brackets in brackets | 64 |
| numbers from a script | 1,024 |
| steps of a script for one picture | 200,000, and half of that in the trial |
| memory of a script | 8 MB |

A script's steps are enough to move 500 things, or to sort 300 and add up 9,000 numbers. `local sin = math.sin` at the top makes loops cheaper.

A visual has one `shade`. It has no inputs, pictures, buffers or entry points of its own. Its functions, types and constants have names that WGSL does not use itself: `soft_max` is fine, `max` is not.
Inside a function a `let` may be called as you like.

## Speed

A picture may take the graphics chip 60% of the time until the next one: 10 ms at 60 pictures a second. When one takes longer, Earshine makes it smaller, down to about a third of each side, and
enlarges it. If even that takes longer than two pictures, or one picture takes longer than a second, the visual is stopped. It gets another chance after 30 s. Screens faster than 120 pictures a
second get every second one.

To see how long yours takes, start Earshine with it: `earshine SONG --visual full:Pulse --report --seconds 20`. At the end it says how many pictures there were, how long each took, and what was decided
about their size.

## When something is wrong

The sentence stands where the picture was. It goes by itself when the file is right again.

| Earshine says | What to do |
|---|---|
| "Line 7: no definition in scope for identifier: `colr`" | the graphics chip's own words for a mistake in that line of `visual.wgsl`. This one: nothing is called `colr` |
| "Line 7: this ( is never closed" | look for its other half from there on |
| "missing fn shade" | write it exactly like in the first example: `fn shade(uv: vec2f, px: vec2f) -> vec4f` |
| "One point would take 453,287 steps because its functions call each other so often. 60,000 are allowed." | call the costly function once, and keep what it gives in a `let` |
| "Line 7: this is too long. Split it into several lines with let." | do that |
| "Line 7: max is a name of WGSL itself. Give yours another one." | rename your function, type or constant |
| "Line 7: a visual has no inputs or entry points of its own. …" | take out what begins with `@group`, `@compute` and the like |
| "visual.lua line 3: it calculates with something that has no value" | a name in that line is not spelled right, or has nothing in it yet. Without a line: Earshine cannot tell which one it was. `error("here")` in several places helps to find it |
| "visual.lua: it takes too long" | fewer rounds of its loops |
| "visual.lua: it needs too much memory" | it keeps something for every picture. Let go of the old ones |
| "It is too much for this computer." | fewer rounds of loops, fewer octaves of `fbm`, fewer calls of `before` and `band` |

Nothing but black? A picture that is not a number somewhere (0 divided by 0, the root of something below 0) is black there. Otherwise give back `vec4f(uv, 0.0, 1.0)`: red to the right and green to
the bottom. If you see that, the visual runs, and its own light is too dark.

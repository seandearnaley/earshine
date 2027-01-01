# The look: Hi-fi

Chosen by the owner on 2026-12-31 from three directions. The picture is [look/1-hi-fi.png](look/1-hi-fi.png).

A real device from the shop window: a brushed metal body, raised keys that go down when pressed, and one dark glass display that
does all the glowing. The glass is the thing to remember. Everything around it stays quiet.

- **Colour means something.** Amber on dark glass is what plays now, on the display and in the list. Orange is a lamp or the
  position. Red is only for tracks that cannot be played.
- **Nothing moves by itself** except the time, the position and the level display.
- Not a copy of Winamp: no skins, no beveled grey boxes, no green-on-black digits.

`look/look.blood` holds these values as constants. When one changes, change both.

## Colours

| Name | Value | Used for |
|---|---|---|
| `body` | `#d8dde1` to `#b9c1c7`, top to bottom | the window |
| `ink` | `#1b2429` | text and icons on the body, on keys and in the list |
| `quiet` | `#48555c` | numbers, artists and lengths in the list |
| `wrong` | `#a3271c` | a track that is missing or broken |
| `glass` | `#0f3331` to `#08201f`, top to bottom | the display |
| `glow` | `#ffc861` | the title and the time on the glass, and the playing row's text |
| `glow_soft` | `#e3b25b` | the second line on the glass |
| `level` | `#3fd0a9`, its tops `glow`, unlit `#17403d` | the level display |
| `key` | `#f4f6f7` to `#cfd5d9` | a key |
| `key_hover` | `#ffffff` to `#dbe0e4` | under the pointer |
| `key_down` | `#c3cacf` to `#dde2e5` | pressed |
| `key_side` | `#8d979e` | the 3 pt side of a key, and the edge of a knob |
| `lamp` | `#ff9d1c` on, `#a9b2b8` off | shuffle and repeat |
| `slot` | `#7d888f` | the groove of a bar |
| `position` | `#e08a1e` | the played part, and the line on its knob |
| `list` | `#eceff1` | the list |
| `strip` | `#dde2e5` | the line in the list while music is being found, and the left part of About, which ends in a line of `#c5cdd2` |
| `selected` | `#c9d3d9` | selected rows |
| `playing` | `#0d2b2a`, selected `#1d4a47` | the playing row |

Contrast, computed: ink on the body 8.7 or more, on the list 13.7. Quiet on the list 6.7, on a selected row 5.1. Wrong 6.3 and 4.8.
Glow on the glass 8.9, soft 7.0. Glow on the playing row 9.8, selected 6.4. All text is above 4.5.

Blood mixes see-through colours as light, not as numbers. A share of black looks weaker there than in a drawing program and a share of
white much stronger. `black` in `look/look.blood` evens that out. White on the glass has to be chosen by eye.

A lamp's two states also differ for someone who cannot tell the colours apart: on is a glow around it, and the icon says "1" when only
one track repeats.

## Type

| Face | File | Used for |
|---|---|---|
| Doto Black | `look/fonts/Doto-Black.ttf` | the title and the time on the glass. Nowhere else |
| Barlow Semi Condensed Medium | `look/fonts/BarlowSemiCondensed-Medium.ttf` | everything else |
| Barlow Semi Condensed SemiBold | `look/fonts/BarlowSemiCondensed-SemiBold.ttf` | titles in the list, and words on keys |

Both families are under the SIL Open Font License 1.1, which allows shipping them. The licences are beside the files. The plan said two
files at most. The bold titles of the chosen picture need a third, and the owner agreed.

Letters the faces lack, such as Japanese, come from the system. A file that is missing does no harm: the system's face takes its place.

| Text | Wide | Narrow |
|---|---|---|
| title and time on the glass | 38, line 44 | 27, line 34 |
| second line on the glass | 18, line 24 | 15, line 20 |
| list: title, artist, length | 15.5 | 15.5 |
| list: number | 14.5 | 14.5 |
| keys with words, count and length | 15 | |

What is too long ends in "…". Nothing else moves for it.

## Layout

Wide from 700 pt of width and 480 of height, narrow below. The window opens at 880x600 and is at least 560x360.

| | Wide | Narrow |
|---|---|---|
| edge of the window | 24 | 14 |
| glass, height | 176 | 104 |
| cover | 136 | 76 |
| cover from the left of the glass, and to the text | 20 | 20 |
| glass to position bar | 20 | 14 |
| position bar to keys | 36 | 28 |
| keys, height | 42 | 34 |
| keys: previous, stop, next, shuffle, repeat | 52 | 44 |
| key: play | 92 | 77 |
| between keys | 4 | 4 |
| before shuffle | 16 | 6 |
| volume bar | 150 | 96 |
| keys to list | 18 | 14 |
| list to the bottom | 52 | 12 |
| keys with words, height | 30 | not shown |
| rows | 28 | 28 |

- On the glass, wide: cover, then title, artist and album, and the level display below them. Narrow: cover, title and artist.
- Without the bottom row, its three actions stay on the keyboard, and in the list while it is empty.
- A row: number (right-aligned at 38, further right from 1,000 tracks on), title (42% of the width), artist, length. The list's own edge is 14.
- The scrollbar lies in the list's right edge: 6 wide, 4 from the edges, `slot` coloured, at least 28 long.
  It is there when the list is longer than its place.
- A visual fills the glass (see The visualizer). The editor takes the place of the list (see The editor). The keys stay where they are.

## Shapes

- **Glass:** radius 8, a shadow inside its upper edge, a light line under it, and one slanted sheen across it, as bright as white at 3.5% in the picture.
- **Key:** radius 5, a light line at its upper edge, a side of 3, a soft shadow. Pressed, it sinks by 2 and its side is 1.
- **Knob:** radius 3, metal from left to right (`#e6eaec`, `#fbfcfc`, `#c3cacf`). Position 22x20, volume 16x26, a visual's setting 16x22.
- **Groove:** 6 high, radius 3, a shadow inside its upper edge.
- **List:** radius 6, a shadow inside its upper edge.
- **Level display:** 44 columns of 7 lights, 5 high and 3 apart, deep sounds on the left. A light is 6 dB. The top two are amber. It
  shows the song itself, so the volume does not change it. After a stop it falls dark.
- **Focus ring:** Blood's own, 1.5 wide in the colour of the text, 3.5 outside the key, the knob, the glass or the list. Only for who came with
  Tab: a click gives the keyboard back to the window. Blood draws it only around a box that names the control (`focus_for`).
- **Landing line** while dragging: 2 high, `position` coloured, with a dot of 6 at its left end.

## The visualizer

One picture, in one of three places. It is on at the first start.

| Place | |
|---|---|
| On the glass | behind the cover, the title and the time, in place of the level display |
| In a window of its own | 480x270 at first, at least 240x135. Its size and place are remembered. If its screen is gone, it opens in the usual place |
| Full screen | that window made full. The display stays awake while music plays. A file dialog leaves it first |

- **Text on it:** black at 95% under the text, and only there. Beyond the text it fades out over some 45 points, as one soft shadow. So amber stays
  readable (at least 4.5 to 1) on a white picture. The sheen on the glass is a third as strong.
- **A new track in full screen:** title and artist in the lower left for 4 s, in the glass's face, larger on a larger screen.
  Messages stand there too, since the player is hidden then. What does not fit beside the small keys goes above them.
- **Small keys** in the picture's lower right, 36x28 each: next visual, settings, window of its own (or back into the player), full screen
  (or leave it). They come with the pointer or with Tab. In full screen the pointer and the keys go after 2 s of rest.
- **The picture itself** is a control: two clicks or Enter make it full.
- **What was changed** is said for 2 s: the visual's name after X, "Calm on" or "Calm off" after C.
- **Paused**, the picture comes to rest in 2 s and then costs nothing. A covered or minimised window is not drawn for.
- **Turned off**, the level display is back and the graphics memory is given back.
- **Without a usable graphics card** the glass says "Visuals need a graphics card that Earshine can use. The music plays on." once, and
  the level display is there. A card that goes away is asked for again after 1, 2 and 4 s.
- **A visual with a mistake:** "ripples cannot be shown. Line 7: no definition in scope for `colr`" stands where the picture was: under the track's name on the glass, in
  the middle of its own window or the full screen. It stays until the file is right, and then the picture is back by itself. No window closes for it.
- **A visual that is too much,** at its smallest size or because a picture took longer than a second: "Ripples is too much for this computer. Press X for another visual."
  The level display is back. After 30 s it gets one more chance, since another program may have been the reason. After that someone has to ask for it.
- **The graphics card stops** while somebody else's visual is shown: "The graphics card stopped while Ripples was shown, so another visual takes its place." It is one of ours.
- **Earshine or the computer ended** while somebody else's visual was shown in its first ten seconds: at the next start "Earshine ended while ripples was shown. Press X for
  another. Saving its file tries it again." stands where the picture was. Coming back to it with X, or L twice, tries it again too. When the picture gets much larger, as in full
  screen, the ten seconds begin again. Between ten seconds and ten minutes one such end is forgiven, as it may have been a power cut, and the second one in a row is not.
- **A new visual:** "Ripples is here. Press X." for 4 s, and X leads to it first. Several: "3 new visuals are here. Press X."
- **Dropped on the window,** a folder with a `visual.wgsl`, or a single `.wgsl` file, is copied to the person's own visuals and shown at once: "Ripples was added." for 4 s, even
  when visuals were off. When the name is taken it becomes "Ripples 2". Songs in the same drop go to the list as always, and so does music that lies beside the visual.
  When it cannot be added: "Ripples cannot be added. The disk is full.", or what else is in the way.
- **No visual at all:** "There are no visuals. Put Earshine's own back, or add one."

| Keys | |
|---|---|
| F, or two clicks on the picture | full screen, and back |
| W | window of its own, and back into the player |
| X, Shift+X | next visual, the one before |
| L | visuals on or off |
| T | its settings, and back to the list |
| C | calm: slow and without flashes. The system's "reduce motion" turns it on, until C is pressed |
| Escape | leave full screen, close the settings |

### Its settings

They take the place of the list while they are open, so that the picture stays in view. T, the small key, "Done" and Escape close them, and the
list is as it was. From full screen T brings the picture back to where it was before. While visuals are off, T turns them on.

| | 880x600 | 560x360 |
|---|---|---|
| names from, bars from, bars wide | 14, 150, 300 | 14, 128, 210 |
| a row, one with a hint | 34, 34 | 34, 52 (60 below keys) |
| a hint | beside the value | below the bar, 14 pt |
| name of the visual, and what it says about itself | first row, scrolls | a row of 40 that stays, with "Done" |
| Reset all, Open folder, Done | in place of the keys below the list | the first two after the last setting |

| A setting | Its control |
|---|---|
| a number, an angle, a seed | a bar, filled up to its knob (16x22, without a line), and the value. Angles in degrees |
| on or off | a key of 58x28 with a lamp that says "On" or "Off" |
| one of several words | a key for each, the lamp lit on the one. Those that do not fit go into another line |
| a colour | a patch of 40x26, bars for hue, strength and brightness with the colours they lead to, and its `#` number |
| a place, or several numbers | a bar for each |
| hidden, or only shown by the shader | nothing |

- **A value that was changed** is semibold and in `ink`, a default is `quiet`. Backspace, or two clicks on a bar, set it back.
- **A bar moves** by the setting's own step with the arrows, by a tenth of its range with Page Up and Page Down. Home and End are its ends.
- **Tab** goes through all settings, also those out of view, and brings each into view. The arrows scroll when no setting has the keys.
- **Nothing to set:** "Corona has nothing to set." in the middle. One that cannot be shown says why there.
- **The keys of the list** do nothing meanwhile, and dropped files go to its end.

## The editor

It takes the place of the list. The glass, the position bar and the keys stay where they are, and show the edit: its length and its place.
Pictures: [wide](look/editor/drawn-wide.png), [narrow](look/editor/drawn-narrow.png), [all states](look/editor/drawn-states.png).

| | 880x600 | 560x360 |
|---|---|---|
| ruler with the times | 22 high | 22 high |
| strip at the foot: what is selected, and what can be done with it | 42 high | not there. Questions and the saving stand where the keys were |
| keys below | words | icons, 38x28 |

- **It shows the playing track,** and the music stops at the song's end while it is open. Next and Previous take the editor along.
- **The waveform** is `ink`. With a selection, the rest is `quiet`. It goes along with the music, unless someone looks elsewhere or sees less than 2 s.
- **A selection** has an edge with a small grip on each side, which can be dragged. The grey handle at the bottom moves along the song and is there when not all of it is shown.
- **The strip** says the exact times of the selection and its length, or the song's length and "Edited, not saved" or "Edited and saved".
- **Keys that can do nothing now** are dimmed, and screen readers say so.
- **Nothing is asked when it closes.** Edits stay, also after Earshine was closed. The list plays the original, and its row says "Edited" before the length.
- **Save** asks "Save a copy, or replace the original?" Replacing asks once more: "Replace “Ripples”? The old file goes to the Trash." Cancel has the focus there, so Enter does no harm.
  What cannot be replaced, such as an MP3, says why and offers the copy.
- **While a song is saved** the strip shows how far it is, with "Stop". The music plays on, and nothing can be changed until it is done.
- **A track that cannot be read:** "This track cannot be edited", and why, in the middle.

| Keys in the editor | |
|---|---|
| E | open and close it |
| a click, a drag in the waveform | the position, a selection. Shift+click moves its nearer end |
| `[`, `]` | the selection begins or ends where the music is |
| Shift+Left, Shift+Right | the selection shorter or longer, by what one point shows |
| Enter | play the selection once |
| Up, Down, or Cmd or Ctrl with the wheel | closer, further. Down to single frames |
| the wheel, Page Up, Page Down, Home, End | along the song |
| Cmd or Ctrl with A, C, X, V, Z | select all, copy, cut, paste, undo. Redo is Shift with Z, or Y |
| Cmd or Ctrl with T, N, S | trim, normalize, save |
| Cmd or Ctrl with Left, Right | fade in, fade out. Without a selection: up to the position, or from it to the end |
| Delete or Backspace | delete the selection |
| Escape | take the selection away, then close |

## About Earshine

It takes the place of the list, like the settings. F1 opens and closes it, and so does a small key "?" of 30 beside the count, or alone
in the bottom row while the list is empty. The small window has F1 only. Escape and "Done" close it. Drawn in `look/release/about.png`.

- **Left, 318 wide on `strip`:** the icon, 66, with "Earshine" (24, semibold), the version and "Made with Blood". Then a row of 34 each for
  "Lists and edits" and "Your visuals" with a key "Open folder", and one for the page's address with "Copy address". What does not exist
  has no row: no folders with `--session none`, no address until Earshine has a page (`PAGE` in `app/about.blood`).
- **Right:** the licences, 15 on 21, paragraphs 10 apart: first what is in Earshine in a few lines, then every licence in full, from
  `LICENSE` and `NOTICES.txt` beside the program. Line ends made for paper are taken back, so the text fills the width it has.
- **Bottom row:** "Copy all licences" and "Done".
- **Small window:** all of it in one column that is scrolled, with "Copy all licences" beside the heading.
- The arrows, Page Up, Page Down, Home, End, the wheel and the bar at the right scroll it. Tab brings its keys back into view.

## When there is nothing, or something is wrong

- **Empty list:** in its middle "Nothing to play yet" (18, semibold), "Drop music files or a folder here, or add them:" and the keys
  "Add files" and "Add folder". The bottom row has only "?" then. While files hover, a line of 3 in `position` goes around the list.
  What is dropped there plays at once, unless something is still heard. What the keys add waits for Play.
- **Finding music:** nothing for the first 0.3 s. Then a strip of 42 at the bottom of the list with the count and a key "Stop". The
  list is that much shorter meanwhile: no row is covered, none moves. In an empty list the words in the middle change instead.
- **A track that cannot be played:** the row in `wrong`, with "File not found" or "Cannot be played" in place of the artist. Selected, it
  gives the whole reason, which gets the room it needs: the length goes, and then the title gets shorter.
- **A drive that is not connected:** the track and its place stay. Several tracks that fail in a row make one message, not one each.
- **Earshine is already open:** the second one shows the last saved list and plays, but keeps no changes. The glass says so at the start,
  and the window's title ends in "(read-only)". Saving a playlist still works.
- **Nothing in the list can be played:** the glass says so, and what to do, for as long as it is true. The position stays where it was.

## Keys

| Keys | |
|---|---|
| Space, V, N, P | play or pause, stop, next, previous |
| Left, Right | 5 s back or on |
| Up, Down, Page Up, Page Down, Home, End, with Shift to extend | move in the list. The first press starts at the playing track |
| Enter | play the selected track |
| `+`, `-` | volume by 5% |
| S, R | shuffle, repeat |
| Delete or Backspace, Alt+Up, Alt+Down | remove, move the selection |
| Cmd or Ctrl with A, Z, O, Shift+O, S | select all, undo, add files, add a folder, save the playlist |
| F, W, X, Shift+X, L, C, T | the visualizer, see there |
| E | the editor, see there for its own keys |
| F1 | About Earshine |
| Escape | leave full screen, close the settings or About, give up a drag, stop finding |
| Tab, Shift+Tab | to the next control or the one before. There Space and Enter press it |
| on a bar: arrows, Page Up, Page Down, Home, End | 5 s or 5%, 30 s or 20%, the start, the end |

The media keys of the keyboard and of headphones work too, also while another window is in front, and the system's own small player
shows the track and its place. Play always plays and Pause always pauses, only the key for both changes sides.

Every control has a name and a state for screen readers. What is only drawn is hidden from them (`v.decorative()`).

## Icons

Ours, drawn on a grid of 24 with lines of 2: previous, play, pause, stop, next, shuffle, repeat, repeat one, volume, volume off,
next visual, window of its own, back into the player, full screen, leave full screen.
They are in `look/icons.blood`. The same shapes on every system.

**Earshine's own icon** is "Earthshine": a dark disc with a thin rim of light, and on it the rings of the empty cover. Its drawings are in
`art/`: one for 128 points and up, and one each for 64, 32 and 16, where thin lines would be lost. `python3 art/make_icons.py` makes all
files in `art/icons` from them. The Mac's has air around it, as icons there do; on Windows and Linux it fills its place.

## Motion

| What | How long |
|---|---|
| a key going down or up, a selection, a row's hover | at once |
| a new cover | fades in 160 ms |
| level display, falling | from full to nothing in 600 ms. It rises at once |
| everything else | no motion |

"Reduce motion" changes nothing in the player: nothing travels across the window, and a fade is no movement. A visual turns calm.

The list goes along with the music: when the playing row was in view, the next one comes into view too, in the middle if it was outside.
Whoever has scrolled elsewhere stays there. Previous and Next always bring the row into view.

## Words

Plain and short, and each says what to do next. No exclamation marks, no "Oops". Buttons say what they do: "Add files", "Add folder",
"Save playlist".

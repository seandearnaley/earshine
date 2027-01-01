# Stage 5: what was decided on the way

The plan is `stage-5-editor.md`. Where it left something open, or turned out to be wrong, this was decided while building. Each line says what, why, and what it costs if it was wrong.

## The list of pieces

- `Edit.copy` is called `Edit.part`: Blood reserves the word `copy`. None.
- The selection lives in the edit, not in the window's part: undo has to bring it back with the same step. None.
- `Edit.from(take)` checks a kept edit that may be broken. Undo is also limited to 200,000 pieces in all (20 MB). Cost: the oldest steps of a huge edit are forgotten.
- A place inside what a paste replaces keeps its distance to the beginning, at most the end of what came. Cost: one rule to change.

## Playing it

- The tables that check a FLAC are safe for two threads now. Not in the plan, found by reading. None.
- An edit has a quarter of a second ready before it starts: an M4A on Windows had a gap in its first 60 ms. Cost: some edits begin a few ms later.
- The test for clicks uses a small made-up band, since Blood does not link native code of packages that only tests need. The 2,400 places in real songs were measured by hand, see `measurements.md`. Cost: they are not tried with every change.
- `LetGo` also forgets what was to follow. Otherwise the next song would begin while the file is replaced. None.

## The waveform

- It counts in the file's own frames and keeps the lowest and highest of both sides together, 16 bits each: one waveform serves edits of any rate. None.
- A new song to read ends the one before, and the window asks for one file after the other. None.
- The reader of the waveform can let go of its file too: Windows cannot replace an open file. None.

## Saving

- Noise is added only to samples that are no whole step, so sound that was not changed stays exact. None.
- Above full level is held at full level in floating-point WAVs too, as in the speakers. Cost: room above full level that nobody hears.
- A WAV's names are written twice, as LIST and as ID3: many programs read only one, and only ID3 holds the cover. "7/12" becomes "7" when the kind of file changes. Cost: a few hundred bytes.
- One song is saved at a time, and no edit can be changed meanwhile, of other songs neither. Another song can be looked at. Cost: a wait of seconds.
- A copy cannot be saved over a file the edit takes sound from. Cost: another name has to be chosen.

## Edits that stay

- A song can have several kept edits, one for each state of its file, and only the one that fits shows. Otherwise a new edit would delete the one that waits for the old file. None.
- When a pasted part's file is gone or was changed, the whole edit is set aside, with that file's name: playing it with a hole would be worse. Cost: the rest waits too.
- Files nothing is from any more are left out before an edit is kept. None.

## Replacing the original

- On Linux `/tmp` has no wastebasket, and some network drives have none. A song there can only be saved as a copy.
- On Windows the deletion is stopped when the system would not use the Recycle Bin. Without that a network drive deletes for good without a word. None.
- Only regular files are thrown away, never a folder or a link. Cost: a song that is a link can only be saved as a copy.
- What cannot be noted in `edits.json` first (a second Earshine, no folder, disk full) is not replaced: between the two moves that note is all that says where the new file belongs.
- It runs in the task that writes `edits.json`, so that nobody else writes it meanwhile. None.
- Giving the new file its name is tried for 2 s, since a virus scanner on Windows often holds a new file for a moment. Then it says so, and the next start tries again.
- When the new file has vanished before the old one is thrown away, nothing is replaced. None.

## The window

- The picture stands still while less than 2 s are shown: turning the page many times a second would flicker. Cost: someone close up may have to scroll to the music. A click or Space brings it back.
- Without a selection, Shift+click selects from the place that is heard.
- Fades and Normalize keep the selection, the other changes take it away: one wants to hear the part just faded (Enter).
- "Silent" is below 0.0001, not exactly 0. Otherwise a decoder's rounding noise would be made 30,000 times louder.
- Normalize measures the part that was selected when it was pressed.
- The whole song cannot be deleted: an empty song cannot be played, drawn or saved.
- Who sees the whole song sees the whole song after a change too. Who is closer stays where they are.
- With the editor open, a song that cannot be played does not lead on to the next one. Cost: one has to press Next.
- While an edit plays, the list keeps the length and state of the song's own file.
- "Edit song" stands beside "Save playlist" in the wide window. The narrow one has no such key, as it has none of the others. Cost: one key moves.
- The waveform is a stop for Tab, as the list is, so that a screen reader can read the selection. Cost: one Tab more.
- The list says "Edited" before the length. The plan asked for a mark and drew none. Cost: another mark.

## The visualizer

- The crash of NVIDIA's driver when a visual is closed on a busy Windows PC is older than this stage, and was cured in it because it could end the program for anybody. Cost: a few MB stay in use after a visual was shown.

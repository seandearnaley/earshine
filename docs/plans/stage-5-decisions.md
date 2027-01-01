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
- Above full level is held at full level, as in the speakers. Only a floating-point WAV keeps what is above, since it has room for it and the song may have had it there before. None.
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

## After the review

One fresh reviewer read the whole stage and found eight ways to lose or damage something, most of them shown by a failing test. All are cured, and each has a test that failed before. So has the limit for floating point above.

- **A file that gives less than it did is not saved.** Before, the missing rest was saved as silence, and "Replace original" would have thrown the good file away. Up to 0.05 s may be missing at the end, since not all readers count alike there. A WAV or FLAC that is shorter than it says is named when it is opened, and can still be edited as far as it goes. Cost: a song that is broken in the middle cannot be saved.
- **Files are compared, not names.** The task that saves asks the system whether two names lead to the same file: other letters on a Mac or Windows, a link, another way to the folder. Cost: none known; drives that give no number for a file are compared by their full path.
- **A file has to be the one that was edited.** Its size and time are compared before saving, after saving, and before the old file goes to the wastebasket. Cost: a program that only writes names into the song also stops the saving.
- **What was pasted is checked too.** When the other file was changed since the copy, the paste is taken back, and with it the steps of undo. Cost: those steps.
- **The dialog saves the song it was opened for,** also when another one plays by then. Replacing needs the editor to show that song.
- **Edits that wait for a file stay** until that file is back and they are changed, however many newer edits the song gets. Cost: they stay in `edits.json` if the file never comes back.
- **A finished file that could not get its name is not written again.** "Replace original" only tries the name once more. What was changed since has to be undone first, for the old file is in the wastebasket by then. Cost: a rare case with one more step.

Known and left as they were, because nothing is lost by them. **All of them were mended in stage 6:**

- Closing the editor while the original is being replaced leads to a wrong place in the song.
- A selection made before the song's sample rate is known can move.
- Deleting and undoing with keys says nothing to a screen reader.
- A name that is nearly as long as the system allows cannot be saved, for the unfinished file has a longer one.
- Replacing a song sets aside edits of other songs that use a piece of it, and blames another program.
- Normalize shows no progress, and pressing it again starts over.
- With the editor closed, saving shows neither how far it is nor "Stop".
- Some sentences read badly: "An WAV can only be saved as a copy", and one for a file without an ending.

Set aside by the reviewer, and decided:

- Tiny pieces from far apart in a song may stutter on Windows, where one jump in a file can take 16 ms. An edit by hand does not look like that. Cost: gaps in a strange edit, and none in what is saved.
- Two Earshines saving under the same name at the same moment: the last one wins, as with any two programs.
- Ten hours of music were only checked by calculation and with the waveform's tests. Cost: a slow or refused edit of such a file.
- Surround sound is saved as stereo, as it is heard. Cost: who replaces such a song keeps the original only in the wastebasket.
- The system's dialog asks before another song is saved over. Earshine does not ask again.
- Replacing keeps names and cover, but not other parts of a WAV (markers, loops) nor the file's permissions. Cost: who needs them has to save a copy.
- A second Earshine keeps no edits and says so.
- The dialogs of Windows and Linux were read and not pressed. Cost: seen the first time somebody saves there.

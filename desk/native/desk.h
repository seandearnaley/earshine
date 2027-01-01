// The C side of dropped files, dialogs and media keys. An event is a letter, x, y, then texts, with a zero after each:
// H hover, L leave, D dropped paths, U dropped addresses (one text, one a line), P picked paths, V picked addresses,
// N nothing picked, and why. X something went wrong, and what. K a media key (x: its place in `enum key`), S a place in the track (x: milliseconds).
#pragma once
#include <stddef.h>
#include <stdint.h>

// Called by Blood.
uint32_t es_desk_attach(double scale);               // on the window's thread. 1 when files can be dropped on it
uint64_t es_desk_next(uint8_t *event, size_t cap);   // the next event's size, 0 for none; one that does not fit stays
uint32_t es_desk_pick(uint32_t kind, const uint8_t *name, size_t len);  // 0 files, 1 a folder, 2 where to save a list, 3 a song (`name` with its folder and ending). 0: one is open
void es_desk_show_folder(const uint8_t *path, size_t len);  // in the system's file manager. An event says when it cannot
void es_desk_push(const uint8_t *event, size_t len);
// What the system shows of the music, from now on. Only then do media keys come here.
void es_desk_playing(const uint8_t *title, size_t title_len, const uint8_t *artist, size_t artist_len,
                     const uint8_t *album, size_t album_len, double seconds, double at, uint32_t runs);
void es_desk_nothing(void);
void es_desk_close(void);
void es_desk_give_front(void);  // another program may come to the front. Only Windows asks for this
void es_desk_leave_folder(void); // the one the program was started in, so that it can be moved. Paths have to be whole by then
void es_desk_sorry(const uint8_t *text, size_t len);  // there is no window to say it in. Only Windows needs this, and it waits
// macOS, before there is a window: what the Finder asks to open, a zero after each, and the size. It waits a moment for it.
uint64_t es_desk_asked(uint8_t *paths, size_t cap);
void es_desk_to_front(void);    // the player's window, on its thread
// Bits: 1 it is there, 2 it is full, 4 nobody can see it. `own` is the visual's window, the other one the player's.
uint32_t es_desk_window(uint32_t own);
// The next time this window is drawn it has a picture that was asked for at that time (the clock is es_out_now's).
void es_desk_carry(uint32_t own, uint64_t asked_ns);
uint32_t es_desk_seen(uint64_t *asked_ns, uint64_t *seen_ns);  // 1 and when one was on the screen. Only macOS tells
uint64_t es_desk_frame_ns(uint32_t own);  // how long its screen shows one picture, or 0
void es_desk_pointer(uint32_t show);  // over the visual's window
void es_desk_awake(uint32_t on);      // the display
uint32_t es_desk_still(void);         // 1 when the system wants little motion
// Holds a file for this program alone, until it lets go or ends, however it ends. 0: another has it. -1: nobody can say.
int64_t es_desk_hold(const uint8_t *path, size_t len);
void es_desk_let_go(int64_t hold);
// Puts a file where the person can bring it back, and waits for it. Never deletes one: -1, and nothing has changed, when it
// cannot be brought back. Else the size of its new place, 0 when the system does not say.
int64_t es_desk_throw_away(const uint8_t *path, size_t len, uint8_t *place, size_t cap);
void es_desk_fake_drop(const uint8_t *paths, size_t len);  // tests: through the system's own drag data
void es_desk_fake_no_bus(void);                            // tests: as without a desktop. Nothing is shown to the system
void es_desk_fake_bus(const uint8_t *address, size_t len); // tests: Linux, this bus instead of the person's
void es_desk_fake_key(uint32_t key);
void es_desk_fake_seek(double seconds);

// Shared by the C files. Any thread.
void desk_event(char kind, int x, int y, const char *texts, size_t len);
int desk_alone(void);         // a test wants no desktop
int desk_open_dialog(void);   // 1 when none was open yet
void desk_no_folder(void);
struct DBusConnection *desk_bus(void);  // Linux: to the desktop's bus, or the test's. NULL when there is none
int desk_own_bus(void);                 // Linux: it is the test's
void desk_picked(char kind, const char *texts, size_t len);  // and the dialog is closed
enum key { KEY_PLAY, KEY_PAUSE, KEY_TOGGLE, KEY_STOP, KEY_NEXT, KEY_PREVIOUS };
void desk_key(enum key key);
void desk_seek(double seconds);

// Each system's own. On the window's thread. The texts end with a zero and are gone after the call.
typedef struct { const char *title, *artist, *album; double seconds, at; int runs; } Music;
void desk_show(const Music *m);  // NULL: nothing is there to play
void desk_end(void);
void desk_awake(int on);  // only when it changes

// The C side of dropped files and dialogs. An event is a letter, x, y, then texts, with a zero after each:
// H hover, L leave, D dropped paths, U dropped addresses (one text, one a line), P picked paths, V picked addresses,
// N nothing picked, and why.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Called by Blood.
uint32_t es_desk_attach(double scale);               // on the window's thread. 1 when files can be dropped on it
uint64_t es_desk_next(uint8_t *event, size_t cap);   // the next event's size, 0 for none; one that does not fit stays
uint32_t es_desk_pick(uint32_t kind, const uint8_t *name, size_t len);  // 0 files, 1 a folder, 2 where to save. 0: one is open
void es_desk_push(const uint8_t *event, size_t len);
void es_desk_fake_drop(const uint8_t *paths, size_t len);  // tests: through the system's own drag data
void es_desk_fake_no_bus(void);                            // tests: as on a Linux without a desktop

// Shared by the C files. Any thread.
void desk_event(char kind, int x, int y, const char *texts, size_t len);
int desk_open_dialog(void);   // 1 when none was open yet
void desk_picked(char kind, const char *texts, size_t len);  // and the dialog is closed

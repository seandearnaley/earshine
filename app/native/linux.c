// Linux: a setting that has to be made before the window opens.
#include <stdlib.h>

// Blood 0.0.28 asks for FIFO frames, and with Mesa on GNOME's compositor the window then freezes within
// a second. Mailbox does not. See "Linux" in spikes/first-sound/README.md.
__attribute__((constructor)) static void avoid_fifo_freeze(void) { setenv("MESA_VK_WSI_PRESENT_MODE", "mailbox", 0); }

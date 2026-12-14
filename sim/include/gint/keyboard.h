/* Not for CG100 add-ins: gint's key names are wrong for part of the CG100's
   keyboard and getkey() hands control to the OS. */
#error "Don't include <gint/keyboard.h>: use the keys in cg.h (keys_update(), key_pressed(K_EXE), key_wait())."

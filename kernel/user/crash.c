#include "ulib.h"
void _start(void) {
    puts_("[crash] voy a escribir en memoria del kernel...\n");
    *(volatile int *)0x1000 = 1;
    puts_("[crash] ERROR: esto no debe verse\n");
    exit(0);
}

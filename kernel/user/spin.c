#include "ulib.h"
void _start(void) {
    volatile u32 n = 0;
    for (;;)
        n++;
}

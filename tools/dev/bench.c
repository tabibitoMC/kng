#define main hostgui_main
#include "hostgui.c"
#undef main
#include <time.h>
static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}
#define BW 1920
#define BH 1080
int main(void) {
    fb = calloc((size_t)BW * BH, 4);
    if (gui_init(fb, BW, BH, BW * 4)) {
        puts("gui_init fallo");
        return 1;
    }
    kfree(wall);
    wall = malloc((size_t)BW * BH * 4);
    kfree(wblur);
    wblur = malloc((size_t)BW * BH * 4);
    build_wall();
    T = boot_t0 + 600;
    gui_frame();
    T += 60;
    gui_frame();
    for (int t = 0; t < NTEMAS; t++) {
        tema_aplicar(t, 0);
        T += 100;
        gui_frame();
        double a = now();
        for (int i = 0; i < 20; i++) {
            dirty = 1;
            gui_frame();
        }
        double full = (now() - a) / 20;

        int x0, y0;
        dock_base_center(0, &x0, &y0);
        int x9, y9;
        dock_base_center(9, &x9, &y9);
        a = now();
        for (int i = 0; i < 60; i++) {
            T++;
            gui_mouse_abs(x0 + (x9 - x0) * i / 59, y0, 0);
            gui_frame();
        }
        double dk = (now() - a) / 60;
        gui_mouse_abs(BW / 2, BH / 2, 0);
        T += 50;
        gui_frame();

        Win *w = open_app(A_FILES);
        T += 100;
        gui_frame();
        T += 100;
        gui_frame();
        int sx = w->x + w->w / 2, sy = w->y + 10;
        gui_mouse_abs(sx, sy, 0);
        gui_frame();
        gui_mouse_abs(sx, sy, 1);
        gui_frame();
        a = now();
        for (int i = 0; i < 60; i++) {
            T++;
            gui_mouse_abs(sx + i * 8, sy + i * 4, 1);
            gui_frame();
        }
        double dr = (now() - a) / 60;
        gui_mouse_abs(sx + 480, sy + 240, 0);
        gui_frame();

        a = now();
        for (int i = 0; i < 200; i++) {
            T++;
            gui_mouse_abs(300 + i * 3, 500 + (i % 7), 0);
            gui_frame();
        }
        double mv = (now() - a) / 200;

        closeall();
        T += 100;
        gui_frame();
        a = now();
        open_app(A_SETTINGS);
        int fr = 0;
        for (int i = 0; i < 30; i++) {
            T += 1;
            gui_frame();
            fr++;
        }
        double op = (now() - a) / fr;
        closeall();
        T += 100;
        gui_frame();
        printf("tema %d: pantalla completa %.1f ms | dock lupa %.1f ms | arrastrar ventana %.1f ms | mover raton %.2f ms | abrir ventana %.1f ms\n", t, full, dk, dr, mv, op);
    }
    return 0;
}

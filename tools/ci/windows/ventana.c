#include <windows.h>
static LRESULT CALLBACK wp(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT r;
        GetClientRect(h, &r);
        FillRect(dc, &r, (HBRUSH)(COLOR_WINDOW + 1));
        HBRUSH b = CreateSolidBrush(RGB(217, 16, 35));
        RECT a = {20, 20, 120, 60};
        FillRect(dc, &a, b);
        DeleteObject(b);
        TextOutA(dc, 20, 80, "Hola desde Windows en Viru OS", 29);
        EndPaint(h, &ps);
        return 0;
    }
    if (m == WM_TIMER) {
        PostQuitMessage(0);
        return 0;
    }
    if (m == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}
int WINAPI WinMain(HINSTANCE hi, HINSTANCE p, LPSTR c, int s) {
    WNDCLASSA wc = {0};
    wc.lpfnWndProc = wp;
    wc.hInstance = hi;
    wc.lpszClassName = "viru";
    wc.hCursor = LoadCursor(0, IDC_ARROW);
    RegisterClassA(&wc);
    HWND h = CreateWindowA("viru", "Prueba de Windows", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 420, 200, 0, 0, hi, 0);
    SetTimer(h, 1, c && c[0] ? atoi(c) * 1000 : 8000, 0);
    MSG m;
    while (GetMessageA(&m, 0, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    OutputDebugStringA("ventana-ok");
    return 7;
}

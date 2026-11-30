#!/usr/bin/env python3
"""Resume un .wav grabado por QEMU: duracion, volumen por tramos de 100 ms y frecuencia aproximada (cruces por cero)."""
import sys, wave, struct, math
w = wave.open(sys.argv[1]); ch, sw, fr, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
data = w.readframes(n); print('canales %d, %d bits, %d Hz, %.2f s' % (ch, sw * 8, fr, n / fr))
s = struct.unpack('<%dh' % (len(data) // 2), data)[::ch]
seg = fr // 10; activos = 0
for i in range(0, len(s) - seg, seg):
    t = s[i:i + seg]; rms = math.sqrt(sum(x * x for x in t) / len(t))
    if rms > 50:
        activos += 1; z = sum(1 for a, b in zip(t, t[1:]) if (a < 0) != (b < 0))
        print('%6.1f s  rms %6d  ~%5d Hz' % (i / fr, rms, z * 10 // 2))
print('tramos con sonido:', activos)

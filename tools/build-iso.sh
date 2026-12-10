#!/usr/bin/env bash
# Genera out/ViruOS.iso (arranque BIOS con GRUB) con los kernels de 32 y de 64 bits. Sin Debian, sin Linux.
set -e
cd "$(dirname "$0")/.."
faltan=""
for c in gcc make grub-mkrescue xorriso mformat objcopy python3; do command -v "$c" >/dev/null || faltan="$faltan $c"; done
if [ -n "$faltan" ] || [ ! -d /usr/lib/grub/i386-pc ]; then
  echo "Faltan herramientas:$faltan"
  echo "Instala con:  sudo apt update && sudo apt install -y build-essential gcc-multilib grub-pc-bin grub-efi-amd64-bin xorriso mtools python3 dosfstools fdisk debootstrap cpio gzip"
  exit 1
fi
make -C kernel clean >/dev/null; make -C kernel64 clean >/dev/null
make -C kernel      # kernel de 32 bits
make -C kernel64    # kernel de 64 bits
rm -rf build/iso && mkdir -p build/iso/boot/grub out
cp kernel/viru-kernel.elf kernel/viru-kernel-text.elf kernel64/viru-kernel64.elf kernel64/viru-kernel64-text.elf build/iso/boot/
# Fondos de pantalla (fotos JPG): modulo aparte que el escritorio de 64 bits pone en /Imagenes/Fondos
rm -rf build/fondos && mkdir -p build/fondos/Imagenes/Fondos && cp assets/fondos/*.jpg assets/fondos/CREDITOS.txt build/fondos/Imagenes/Fondos/
( cd build/fondos && find Imagenes | cpio -o -H newc --quiet > ../iso/boot/fondos.cpio )
# rootfs (programas Linux + enlazador dinamico + libc del PC) como modulo de arranque; solo lo usa el kernel de 64 bits
if python3 tools/mkrootfs.py build/iso/boot/rootfs.cpio; then ROOTFS=1; else ROOTFS=0; echo "[aviso] sin rootfs (falta libc estatica: sudo apt install libc6-dev). El ISO igual arranca, sin programas Linux."; fi
# Debian real (opcional): se usa si ya existe build/debian.cpio.gz, o si se pide con  VIRU_DEBIAN=1 bash tools/build-iso.sh
# Se reutiliza un Debian ya creado antes (copia guardada en WSL o en otra carpeta de viru en Descargas) para no volver a bajarlo.
CACHE_DEB="$HOME/.cache/viru/debian.cpio.gz"
if [ "$VIRU_DEBIAN" = 1 ] && [ ! -f build/debian.cpio.gz ]; then
  mkdir -p build
  if [ -f "$CACHE_DEB" ]; then cp "$CACHE_DEB" build/debian.cpio.gz; echo "[debian] reutilizando el Debian guardado"
  else
    VIEJO=$(ls -t /mnt/c/Users/*/Downloads/*/build/debian.cpio.gz /mnt/c/Users/*/Downloads/*/*/build/debian.cpio.gz /mnt/c/Users/*/Desktop/*/build/debian.cpio.gz /mnt/c/Users/*/Desktop/*/*/build/debian.cpio.gz 2>/dev/null | head -1)
    if [ -n "$VIEJO" ] && gzip -t "$VIEJO" 2>/dev/null; then cp "$VIEJO" build/debian.cpio.gz; echo "[debian] reutilizando $VIEJO"
    else bash tools/mkdebian.sh; fi
  fi
fi
if [ -f build/debian.cpio.gz ] && [ ! -f "$CACHE_DEB" ]; then mkdir -p "$(dirname "$CACHE_DEB")" && cp build/debian.cpio.gz "$CACHE_DEB"; fi
if [ -f build/debian.cpio.gz ]; then
  cp build/debian.cpio.gz build/iso/boot/debian.cpio.gz
  python3 tools/mkrootfs.py --debian build/iso/boot/viru-extra.cpio
  DEBIAN=1
else DEBIAN=0; echo "[aviso] sin Debian (para incluirlo:  VIRU_DEBIAN=1 bash tools/build-iso.sh )."; fi
python3 tools/check-mb.py build/iso/boot/*.elf
# Menu de arranque: los 4 modos (64/32 bits, grafico/texto) siempre; con Debian, ademas las entradas con Debian.
# Resolucion: la NATIVA del monitor (UEFI: la mayor que ofrece el firmware; BIOS: la del EDID) al encender la consola grafica de GRUB, y se mantiene
# al arrancar (gfxpayload=keep). Si la consola grafica no se pudo encender (BIOS viejo), la lista de siempre.
# Asi un monitor 1920x1080 ya no queda en 1024x768 estirado (antes en UEFI se usaba la del firmware, que suele ser baja).
LISTA=1920x1080x32,1600x900x32,1366x768x32,1280x1024x32,1280x720x32,1024x768x32,800x600x32,1920x1080x24,1366x768x24,1280x1024x24,1024x768x24,800x600x24
VIDEO='if [ -n "$viru_res" ]; then set gfxpayload=$viru_res; elif [ "$viru_gfx" = 1 ]; then set gfxpayload=keep; elif [ "$grub_platform" = efi ]; then set gfxpayload=keep; else set gfxpayload='$LISTA'; fi'
TEXTO='set gfxpayload=text'
FON="    module /boot/fondos.cpio fondos"
R64="$FON"; [ "$ROOTFS" = 1 ] && R64="    module /boot/rootfs.cpio
$FON"
DEB="    module /boot/debian.cpio.gz
    module /boot/viru-extra.cpio
$FON"
entrada(){ # titulo kernel modulos video
  printf 'menuentry "%s" {\n    %s\n    multiboot /boot/%s\n%s\n    boot\n}\n' "$1" "$4" "$2" "$3"; }
{
  echo 'set timeout=8'
  echo 'set default=0'
  echo 'insmod all_video'
  echo 'insmod gzio'
  echo 'insmod gfxterm'
  echo 'insmod font'
  # UEFI: la lista del firmware (GOP) ya trae solo lo que el monitor acepta -> la mas grande. BIOS: la preferida del monitor (EDID).
  echo 'if [ -n "$viru_res" ]; then set gfxmode=$viru_res; elif [ "$grub_platform" = efi ]; then set gfxmode=2560x1440,1920x1200,1920x1080,1680x1050,1600x900,1440x900,1366x768,1360x768,1280x1024,1280x800,1280x720,1024x768,auto; else set gfxmode=auto; fi'
  echo 'if loadfont unicode; then if terminal_output gfxterm; then set viru_gfx=1; fi; fi'
  if [ "$DEBIAN" = 1 ]; then
    entrada "Virú OS - 64 bits con Debian (grafico)" viru-kernel64.elf "$DEB" "$VIDEO"
    entrada "Virú OS - 64 bits con Debian (modo texto)" viru-kernel64-text.elf "$DEB" "$TEXTO"
  fi
  if [ "$DEBIAN" = 1 ]; then
    entrada "Virú OS - 64 bits con Debian (sin driver USB, si el teclado no responde)" "viru-kernel64.elf nousb" "$DEB" "$VIDEO"
  fi
  entrada "Virú OS - 64 bits (grafico)" viru-kernel64.elf "$R64" "$VIDEO"
  entrada "Virú OS - 32 bits (grafico)" viru-kernel.elf "" "$VIDEO"
  entrada "Virú OS - 64 bits (modo texto)" viru-kernel64-text.elf "$R64" "$TEXTO"
  entrada "Virú OS - 32 bits (modo texto)" viru-kernel-text.elf "" "$TEXTO"
  echo 'submenu "Resolucion de pantalla (elige una y vuelve al menu)" {'
  for r in 3840x2160x32 2560x1440x32 1920x1080x32 1600x900x32 1366x768x32 1280x1024x32 1280x720x32 1024x768x32 800x600x32; do
    printf '  menuentry "%s" { set viru_res=%s; export viru_res; configfile /boot/grub/grub.cfg }\n' "$r" "$r"
  done
  echo '}'
  echo 'menuentry "Apagar" { halt }'
} > build/iso/boot/grub/grub.cfg
# Instalador: imagen de disco arrancable (MBR + GRUB BIOS/UEFI + FAT32) que viru copia al disco duro de la PC.
if [ "$VIRU_SIN_INSTALADOR" != 1 ] && bash tools/mkdisk.sh; then
  DEBIAN=$DEBIAN python3 - <<'PY'
import os
p='build/iso/boot/grub/grub.cfg'; s=open(p).read()
e=("menuentry \"INSTALAR Virú OS en el disco duro de esta PC\" {\n"
   "    if [ \"$viru_gfx\" = 1 -o \"$grub_platform\" = efi ]; then set gfxpayload=keep; else set gfxpayload=1024x768x32,1280x1024x32,1366x768x32,800x600x32,1024x768x24,800x600x24; fi\n"
   "    echo \"Cargando el instalador (puede tardar 1 o 2 minutos)...\"\n"
   "    multiboot /boot/viru-kernel64.elf instalador\n"
   + ("    module /boot/debian.cpio.gz\n    module /boot/viru-extra.cpio\n" if os.environ.get("DEBIAN")=="1" else "") +
   "    module /boot/fondos.cpio fondos\n" +
   "    module /boot/disco.img.gz\n"
   "    boot\n}\n")
i=s.index("menuentry"); s=s[:i]+e+s[i:]
open(p,'w').write(s)
PY
  echo "[iso] con instalador en el disco duro"
else echo "[aviso] ISO sin instalador (falta sudo/losetup/dosfstools o VIRU_SIN_INSTALADOR=1)"; rm -f build/iso/boot/disco.img.gz; fi
# ISO hibrida: arranca con BIOS/Legacy y, si esta instalado grub-efi-amd64-bin, tambien en PCs solo UEFI.
# (En UEFI sin "CSM/Legacy" algunos PC no emulan teclado/raton PS/2: si no responden, activa Legacy/CSM en la BIOS.)
if [ -d /usr/lib/grub/x86_64-efi ]; then
  grub-mkrescue -o out/ViruOS.iso build/iso 2>&1 | tail -3
else
  echo "[aviso] sin grub-efi-amd64-bin: el ISO solo arrancara en modo BIOS/Legacy (sudo apt install grub-efi-amd64-bin)"
  grub-mkrescue -d /usr/lib/grub/i386-pc -o out/ViruOS.iso build/iso 2>&1 | tail -3
fi
( cd out && sha256sum ViruOS.iso > ViruOS.iso.sha256 )
ls -la out/ViruOS.iso
echo "Listo: out/ViruOS.iso"
echo "PC real o VM: mejor en BIOS/Legacy (CSM). RAM: 256 MB o mas (con Debian: 4 GB o mas). Red: solo tarjetas Intel e1000/RTL8139 (en PC real puede no haber red)."
echo "USB booteable: Rufus en modo \"imagen DD\" o balenaEtcher."

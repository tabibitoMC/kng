# viru-kernel64: kernel de 64 bits. Comparte gfx/fs/html/gui/net con el de 32 bits (../kernel).
CC      = gcc
K       = ../kernel
KFLAGS  = -m64 -march=x86-64 -mtune=generic -std=gnu11 -O2 -ffreestanding -fno-pie -no-pie -mcmodel=small -mno-red-zone -fno-stack-protector -fno-asynchronous-unwind-tables -fno-builtin -fno-tree-loop-distribute-patterns -mgeneral-regs-only -Wall -Wextra -nostdlib -I$(K) -DVIRU_ARCH='"x86_64, 64 bits"'
LDFLAGS = -m64 -T linker64.ld -nostdlib -static -no-pie -Wl,-z,noexecstack -Wl,--build-id=none -Wl,-z,max-page-size=4096
OBJS    = kernel64.o proc64.o proc64s.o sock.o blob64.o gfx.o fs.o html.o gui.o net.o hda.o usb.o fat.o ntfs.o imagen.o disk.o kbd.o zip.o

UFLAGS = -m64 -march=x86-64 -mtune=generic -O2 -ffreestanding -fPIE -pie -nostdlib -fno-stack-protector -Wl,-z,max-page-size=4096 -Wl,--build-id=none -Wl,-e,_start -Wl,--no-dynamic-linker

all: viru-kernel64.elf viru-kernel64-text.elf

# Multiboot 1 solo carga ELF32: se enlaza en 64 bits y se convierte el contenedor (el codigo sigue siendo de 64 bits)
viru-kernel64.elf: boot64.o $(OBJS) linker64.ld
	$(CC) $(LDFLAGS) -o viru-kernel64.x64 boot64.o $(OBJS)
	objcopy -O elf32-i386 viru-kernel64.x64 $@
viru-kernel64-text.elf: boot64-text.o $(OBJS) linker64.ld
	$(CC) $(LDFLAGS) -o viru-kernel64-text.x64 boot64-text.o $(OBJS)
	objcopy -O elf32-i386 viru-kernel64-text.x64 $@
boot64.o: boot64.S
	$(CC) -m64 -c $< -o $@
boot64-text.o: boot64.S
	$(CC) -m64 -DNOVIDEO -c $< -o $@
user/hola.elf: user/hola.c
	$(CC) $(UFLAGS) -o $@ $<
user/hola-glibc.elf: user/hola-glibc.c
	$(CC) -O2 -static-pie -o $@ $<
blob64.o: blob64.S user/hola.elf
	$(CC) -m64 -c blob64.S -o $@
proc64s.o: proc64.S
	$(CC) -m64 -c $< -o $@
proc64.o: proc64.c sys_sig.inc sys_net.inc sys_proc.inc sys_mem.inc sys_fs.inc sys_tty.inc sock.h $(K)/viru.h $(K)/fs.h $(K)/net.h
	$(CC) $(KFLAGS) -c $< -o $@
sock.o: sock.c sock.h $(K)/net.h $(K)/viru.h
	$(CC) $(KFLAGS) -c $< -o $@
kernel64.o: kernel64.c $(K)/viru.h $(K)/gui.h $(K)/net.h
	$(CC) $(KFLAGS) -c $< -o $@
%.o: $(K)/%.c $(K)/gui_estilo.inc $(K)/gui_xwin.inc $(K)/gui_extra.inc $(K)/idiomas.inc $(K)/imagen_jpg.inc $(K)/iconos_temas.h $(K)/viru.h $(K)/gfx.h $(K)/gui.h $(K)/fs.h $(K)/html.h $(K)/net.h $(K)/hda.h $(K)/usb.h $(K)/fat.h $(K)/disk.h $(K)/kbd.h $(K)/net_pcnet_virtio.h
	$(CC) $(KFLAGS) -c $< -o $@
run: viru-kernel64-text.elf
	qemu-system-x86_64 -kernel viru-kernel64-text.elf -serial stdio -m 256M -netdev user,id=n0 -device e1000,netdev=n0
clean:
	rm -f *.o *.x64 viru-kernel64*.elf user/*.elf

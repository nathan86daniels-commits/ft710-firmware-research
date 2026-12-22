# in WSL (root), any folder: bash asm_gnu.sh roll_sa.s FFFF2400 -> roll_sa.hex beside it (rx-elf binutils from the simulator's nix store)
set -e; cd "$(dirname "$0")"; B=$(ls -d /nix/store/*-rx-elf-binutils-*/bin | head -1); T=$(mktemp -d)
sed 's/;.*//' "$1" > $T/a.s; $B/rx-elf-as -o $T/a.o $T/a.s; $B/rx-elf-ld -Ttext=0x$2 -e 0x$2 --defsym=_start=0x$2 --defsym=fw_getleft=0xfffb4ebe --defsym=fw_spanidx=0xfff9772f --defsym=fw_setleft=0xfffb4e18 --defsym=fw_level=0xfff9c6ab --defsym=fw_level2=0xfff9c6b0 --defsym=fw_eeread=0xfffb14a4 --defsym=fw_eewrite=0xfffb14ed --defsym=auto_tick=0xffff2600 --defsym=fw_loop=0xfffbbd58 -o $T/a.elf $T/a.o; $B/rx-elf-objcopy -O binary -j .text $T/a.elf $T/a.bin
xxd -p $T/a.bin | tr -d '\n' > "${1%.s}.hex"; $B/rx-elf-objdump -d $T/a.elf | tail -n +7

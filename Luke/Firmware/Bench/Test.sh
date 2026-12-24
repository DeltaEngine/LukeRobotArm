# The recorded rows on a bare riscv32 machine of QEMU against the same Strict code on the PC and the C++ values.
# From the top folder after Build.sh: QEMU=<qemu-system-riscv32> sh Luke/Firmware/Bench/Test.sh
set -e
F=Luke/Firmware/Bench; O=obj/firmware; T=$HOME/.platformio/packages/toolchain-riscv32-esp/bin/riscv32-esp-elf
[ -f $O/pc.txt ] || strict Luke/Firmware/ArmRows.strict > $O/pc.txt
$T-gcc.exe -march=rv32imafc_zicsr_zifencei -mabi=ilp32f -Os $FLAGS -I$O -nostartfiles -Wl,--gc-sections,--no-warn-rwx-segments \
	-T $F/Link.ld -o $O/bench.elf $F/Start.S $F/Bench.c $O/libluke.a -lm
timeout 100 ${QEMU:-qemu-system-riscv32} -M virt -m 32 -bios none -display none -serial stdio -monitor none -icount shift=0 \
	-kernel $O/bench.elf | tr -d '\r' > $O/qemu.txt
python $F/Compare.py

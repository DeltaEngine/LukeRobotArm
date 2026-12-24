# Solve, Forward and Plan of the Strict package Luke as obj/firmware/libluke.a for the ESP32-P4, from the top folder.
# Needs strict, clang (LLVM 23) and the ESP toolchain of PlatformIO. FLAGS=-DLUKE_BLOCK=262144 gives trajectories room.
set -e
F=Luke/Firmware; O=obj/firmware; mkdir -p $O/ll
C=${CLANG:-/c/Program Files/LLVM/bin/clang.exe}; T=$HOME/.platformio/packages/toolchain-riscv32-esp/bin/riscv32-esp-elf
A="-march=rv32imafc_zicsr_zifencei -mabi=ilp32f ${SPEED:--Os} -ffunction-sections -fdata-sections"
if [ -z "$KEEP" ]; then
	strict build $F/ArmPlan.strict web
	rm -f $O/ll/*.ll
	for part in $F/obj/ArmPlan.web-*.o; do "$C" -w -S -emit-llvm -x ir $part -o $O/ll/$(basename $part .o).ll & done; wait
fi
python $F/Extract.py $O/ll ArmPlan_Solve_4 ArmPlan_Forward_3 ArmPlan_Plan_5 strict_is_failure strict_error_name \
	strict_error_named strict_struct_destination strict_list_new strict_list_length strict_list_items > $O/plan.ll
$T-gcc.exe $A -Wall $FLAGS -c $F/Runtime.c -o $O/runtime.o
"$C" --target=riscv32-unknown-elf $A -Wno-override-module -c $O/plan.ll -o $O/plan.o
rm -f $O/libluke.a; $T-ar.exe rcs $O/libluke.a $O/plan.o $O/runtime.o
$T-size.exe -t $O/libluke.a
python $F/Bench/Rows.py > $O/rows.h

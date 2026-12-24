# The Strict package Luke in firmware

`Build.sh` makes `obj/firmware/libluke.a` for the ESP32-P4 from the unchanged Strict code: `Kinematics.Solve`, `Kinematics.Forward` and `Planner.After`. `LukeStrict.h` is its C header. The firmware in `../../Server` does not use it, this is an experiment.

| File | What it does |
|---|---|
| ArmPlan.strict | The three entries with plain numbers |
| Extract.py | Cuts these entries and all they call out of the LLVM output of `strict build ... web`, which already has 32-bit pointers |
| Runtime.c | What they need of the Strict runtime: a fixed block of 8 KB instead of the collector, no traces, one task |
| Calls.h | One call for each recorded row of `../Reference/Reference.csv` |
| Bench | `Test.sh` runs the rows in QEMU, compared with the same Strict code on the PC and with the C++ values |
| Board | The program for the board, a PlatformIO project |

## Results without a board

All 1863 rows are decided like the C++ code and lie within 0.0001 mm of it. With room for trajectories 1220 of 1227 results are bit equal to the PC, the other 7 (of Solve) differ by up to 4 steps of a double, because the C library has its own sine and arc tangent.

| Call | Instructions, average | Most | Memory of the block | Stack |
|---|---|---|---|---|
| Forward | 23,439 | 27,452 | 640 bytes | 964 bytes |
| Solve | 23,160 | 40,841 | 640 bytes | 1,092 bytes |
| Move with limits | 30,988 | 81,179 | 2,416 bytes | 1,540 bytes |
| Trajectory with limits | 5,581,152 | 17,507,155 | 194,512 bytes | 1,844 bytes |

- 84 % of the instructions of Solve are double arithmetic in software, the ESP32-P4 calculates only single floats in hardware.
- At 360 MHz and a guessed 1.5 cycles for an instruction the longest Solve takes 0.17 ms, the longest trajectory 73 ms. Only the board can tell.
- Flash with the C library: 31 KB for Solve, 68 KB for all three. The constants keep 1,408 bytes of the block, 11,000 calls take no more.
- A trajectory needs `FLAGS=-DLUKE_BLOCK=262144`, otherwise it answers `OutOfMemory`: nothing is freed during a call.

## On the board

It needs only the cable: no Wi-Fi, no pins, nothing stored. It replaces the firmware on the board, so flash that again afterwards.

    sh Luke/Firmware/Build.sh
    pio run -d Luke/Firmware/Board -t upload --upload-port <port>
    pio device monitor -p <port> -b 115200

Every ten seconds it prints 10,000 calls: shortest, average and longest time, free memory before and after, the deepest stack, and if the results are bit equal to those of QEMU. It passes when the results are equal, the longest Solve is below 500 microseconds and both memory values are the same.

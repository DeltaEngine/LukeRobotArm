# Luke

The robot arm Luke as a [Strict](https://strict-lang.org) package: geometry, limits, kinematics, commands, the motion queue and a simulated arm. It has no network, no clock and no graphics. The app in `LukeControl` is built on it.

The rules are those of the firmware "Luke Robot v3", r161. Its files are named below without a folder.

| Type | What it holds | Firmware |
| --- | --- | --- |
| `Geometry` | all lengths and speeds, read from the answer of `GET /parameters`; it holds no values itself | constants.h:50-65 |
| `ServoRange`, `Limits` | allowed angles, column 0 to `movableZDistance`, gripper 0 to 100 % | servo.cpp:32-48, constants.h:74, Luke.cpp:337-346 |
| `Kinematics` | joints to position, position to joints, nearest reachable point | kinematics.cpp:13-76 |
| `Trajectory` | path with clearance height, soft start and stop, duration | motion.h:144-161, motion.cpp:606-608 |
| `Command`, `CommandReader`, `Motion` | the JSON of `/move`, same error texts | WebServer.cpp:25-237 |
| `Planner` | checks a motion before it starts, 64 points of each path | motion.cpp:180-300 |
| `MotionQueue` | 16 motions of 16 commands | motion.h:164-227 |
| `Axis`, `Drive`, `SimulatedArm` | the arm in steps of 25 ms, reached, settled, stalled | motion.cpp:455-515, 594-684 |
| `PositionReport` | the JSON of `/position` | motion.cpp:749-852 |

Joints: `base`, `arm`, `roll`, `pitch` and `yaw` in degrees (j1 to j5), `column` in millimetres (p), `grip` in percent.

## What is assumed

- r161 names three motors "Wrist roll", "Wrist pitch" and "Wrist yaw", its own API description says "Hand rotation", "Hand pitch" and "Gripper rotation". `PositionReport` follows the robot.
- The gripper has 2308 motor steps from closed to open. That was measured on one robot; each one finds its own range when it is calibrated, and is faster or slower with it.
- Only the robot knows its lengths. `SimulatedArm.Lengths` and `SimulatedArm.ThreeAxis` stand in for a robot in the simulated arm, the fake robot and the tests, nowhere else.
- `ServoRange` holds the only copy of the joint limits. `GET /parameters` does not give them yet; when it does, the copy goes.
- The limits are those of an arm that is not calibrated. A real arm stores its own, narrower ones: pass them to `Limits`.
- The column speeds up with 600 mm/s², that is a guess. The firmware controls it by its measured position.
- The column never drives slower than 19 mm/s, because its motor always gets a fifth of its power (dcMotor.cpp:111-112). Measured on one robot: 18 mm/s at 5 % and 20 mm/s at 10 %. Between 15 and 100 % it is not measured.
- The simulated servos end exactly at their target. The wrist of the real robot ended 0.4 to 0.5 degrees before it at 5 % speed.
- The base servo turns twice as fast as the base (motion.cpp:306-323), so the base is as fast as the arm.

## Out of reach

`Planner` refuses every position out of reach before the arm moves, for both sides of the elbow, and every point of a path. The higher the hand, the shorter the reach, and after switching on the arm is stretched. So on the way of a trajectory the hand is drawn in to the edge of the reach at its height, and around the column in the same way; a way through the column is refused. The target and the clearance height over it must be in reach, otherwise the error names the greatest height that works there. The recorded firmware does not draw the hand in, so the comparison accepts a path it refused when a point of it lies out of reach.

## Tests

    strict test Luke
    strict Luke/Reference.strict
    strict Luke/FromHome.strict

The second line compares the package with values recorded from the firmware's own code in `Reference/Reference.csv` and prints the largest difference of each kind. `Reference/Build.sh` records them again. The third line runs paths to three places at five heights, always from the pose after switching on.

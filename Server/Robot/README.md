# Luke robot firmware

Runs on the ESP32-S3 of the robot: motors, movements, gripper, gamepad and the HTTP API. You only need
this if you want to change the firmware. To use the robot, no installation is needed.

## Build

1. Install [PlatformIO](https://platformio.org) 6.1.19 or newer, for example as the pioarduino extension
   of VS Code. The first build downloads the compiler and the Arduino framework (about 0.8 GB on Windows).
2. `pio run -e release` in this folder. `-e debug` adds messages on the serial port.
3. Connect USB-C and the 24 V supply, then `pio run -e release -t upload`. USB alone starts the
   controller, but the motors are not found without 24 V.

On Windows do not start the first build from Git Bash, the installation of the compiler refuses it.

This state was built with PlatformIO 6.2.2 on Windows, but not uploaded to a robot from here. `release` takes
1.46 MB and `debug` 1.55 MB of the 3.34 MB for the program (8 MB flash, `default_8MB.csv`).

**The first upload has to go over USB**, also when the robot had the older program of this folder: this firmware
divides the flash differently, and an upload over Wi-Fi cannot change that.

All libraries in `platformio.ini` are pinned to a version, so a later build gets the same code.

## Settings

All values are empty and may stay empty. To set some, create `include/MySettings.h` with all three lines
(git ignores the file):

```cpp
#define WIFI_NAME ""
#define WIFI_PASSWORD ""
#define OTA_PASSWORD ""
```

- Without `WIFI_NAME` the robot opens its own network `Luke-XXXXXX` at the first start. Connect to it,
  open http://4.3.2.1 and choose your Wi-Fi. The robot remembers it.
- With `WIFI_NAME` it uses this network at every start, also when another one was chosen before.
- With `OTA_PASSWORD` you can upload over Wi-Fi: remove the `;` of the three `upload_` lines in
  `platformio.ini` and enter the address of the robot and the password. Without it upload by USB.

## Update without a cable

Open http://luke.local/update and choose `firmware.bin`. This is refused while somebody else is connected. The arm
has to stand still, and it stays stopped until the new firmware runs.
Without a browser:

```sh
token=$(curl -s -X POST http://luke.local/connect | sed 's/.*"token":"\([0-9a-f]*\)".*/\1/')
curl --data-binary @firmware.bin -H "Content-Type: application/octet-stream" -H "Authorization: Bearer $token" http://luke.local/update
```

## Reset button

| Press | What happens |
|---|---|
| Short | The arm halts, a stop or an error is taken back and the connection is free for the next client. If the column had stalled or the arm waits for `/release` after a restart, it moves now like after `/release`. While the robot finds its positions after a start, and during an update a short press does nothing |
| 3 seconds | The robot restarts, the light turns blue. It finds its positions again after you let go |
| Keep holding | 5 seconds after the restart the light turns purple. Let go now and all settings are deleted: Wi-Fi, calibration, parameters and pairing. The firmware stays. The robot then opens its own network again and calibrates all axes at the next start |

If you hold it more than 15 seconds after the restart, nothing is deleted. Do not hold it while you connect the power: the
chip then waits for an upload over USB and does not start.

## Use

Open http://luke.local for the description of the API, `/swagger.json` is the same for programs. The
lengths and limits of your robot are in `/parameters`.

Everybody may read and everybody may stop the robot, but only one client at a time can move it. `POST /connect` gives a token,
every call that changes something sends it in the header `Authorization: Bearer <token>`. Call `POST /disconnect` when you are
done: a running movement is halted and the robot is free. That also happens 5 minutes after the last call with the token.
Web pages can only connect from https://lukerobotarm.com and from addresses of your own computer like http://localhost:8080.

The robot starts moving its axes to find their positions after a new start. Keep the area free and a hand at
the power switch when you try a changed firmware.

The vision module is in the folder `../Camera` and has its own firmware.

## What changed against the older program

Until December 2026 this repository had a smaller program in `Server`. It only did the Wi-Fi and the upload, its motor
library was not used. It is still in the history of git. If you built on it:

- The build is called `debug` or `release` instead of `es32_s3_ota`, and the platform is pioarduino 55.03.311.
- The flash is divided like the 8 MB default of the board instead of `min_spiffs`.
- Upload over Wi-Fi is off until you set `OTA_PASSWORD`.
- The setup page is at 4.3.2.1, and the robot answers as `luke.local` instead of `Luke-<id>.local`.
- `moveRobotCartesian`, `moveRobotJoints`, `homeDC`, `calibrateDC`, `isRobotMoving`, `getPosition` and
  `zeroCurrentSensor` are gone. Movements go through the queue in `motion.cpp` or over HTTP.
- Some values are different: 4096 instead of 4046 steps for a turn of a servo, 370 instead of 373.889 mm for the
  column, 222.55 instead of 237.55 mm for the gripper (237.55 with three wrist axes).

## Licence

Apache License 2.0 like the whole repository. The libraries have their own, see [../THIRD-PARTY.md](../THIRD-PARTY.md).

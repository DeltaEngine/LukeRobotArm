# Luke vision module firmware

Runs on the ESP32-P4 of the vision module: camera picture, loudspeaker, microphone, lights and the HTTP
API. You only need this if you want to change the firmware.

## Build

1. Install [PlatformIO](https://platformio.org) 6.1.19 or newer, for example as the pioarduino extension
   of VS Code. The first build downloads the compiler and the Arduino framework (about 1.1 GB on Windows).
2. `pio run -e release` in this folder. `-e debug` adds messages on the serial port and is the default.
3. Connect USB-C, then `pio run -e release -t upload`. The first upload has to go over USB.

On Windows do not start the first build from Git Bash, the installation of the compiler refuses it.

This state was built with PlatformIO 6.2.2 on Windows, but not uploaded to a module from here. `release` takes
5.51 MB and `debug` 5.58 MB of the 6.55 MB for the program (16 MB flash, `default_16MB.csv`).


All libraries in `platformio.ini` are pinned to a version, so a later build gets the same code. The camera
sensor is chosen there too: SC2336 is set, OV5647 and OV9281 are the other two.

## Settings

Both values are empty and may stay empty. To set them, create `include/MySettings.h` with both lines
(git ignores the file):

```cpp
#define WIFI_NAME ""
#define WIFI_PASSWORD ""
```

Without them the module gets the Wi-Fi from a Luke robot nearby that is already connected, and remembers
it. With them it uses this network as long as it has not got one from a robot.

## What this folder does not contain

- **Voice commands.** They need the speech models of Espressif in a flash partition with the name `model`.
  The partition table in `platformio.ini` has none, so voice commands stay off. The other functions do not need it.
- **Firmware of the ESP32-C6.** The ESP32-P4 has no radio, a second chip does the Wi-Fi. Getting the Wi-Fi
  from the robot needs [esp-hosted-firmware](https://github.com/esphome/esp-hosted-firmware) with ESP-NOW
  on that chip. Uploading this folder does not change the second chip.

## Update without a cable

Open http://vision-xxxxxx.local/update, choose `firmware.bin` and enter the update password. The first update sets the
password, every later one asks for it. Forgotten: connect USB and send the line `clear update password` with 115200 baud.
Without a browser (write letters outside of a-z and 0-9 in the password like in a web address, for example `%21`):

```sh
curl --data-binary @firmware.bin -H "Content-Type: application/octet-stream" -H "X-Update-Password: ..." http://vision-xxxxxx.local/update
```

## Use

Open http://vision-xxxxxx.local (the last six digits of the hardware address) for the description of the
API. The picture is on port 81.

## The voice

What the module says without the web app is in `include/audio_phrases.h`. To change it, edit the texts in
`voice/phrases.py` and run it, its first lines say how. The voice is in the public domain.

## Licence

Apache License 2.0 like the whole repository. The libraries have their own, see [../THIRD-PARTY.md](../THIRD-PARTY.md).

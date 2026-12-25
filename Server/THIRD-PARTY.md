# Third party parts of the firmware

The code in `Server` itself is under the Apache License 2.0, see `LICENSE` in the top folder. This file lists what is not
ours. The libraries are not in this repository: the build downloads them in the versions named in `platformio.ini`.

## If you pass on a built firmware or a device with it

- **ElegantOTA, the page for updates (`/update`), is under the AGPL-3.0**, in both firmwares. Whoever passes on a firmware
  with it has to offer the complete source of that firmware under the terms of the AGPL. The maker also sells a
  commercial licence (ElegantOTA Pro).
- **ESP32Encoder** in the robot firmware asks for this sentence with every copy:

  > This product includes software developed by the "Universidad de Palermo, Argentina" (http://www.palermo.edu/).

- The LGPL parts must stay replaceable by a changed version. With the source here and a build this is the case.
- The speech and video parts of Espressif may only be used on chips of Espressif.

## Robot

| Part | Version | Licence |
|---|---|---|
| [ElegantOTA](https://github.com/ayushsharma82/ElegantOTA) | 3.1.7 | **AGPL-3.0** |
| [ESP32Encoder](https://github.com/madhephaestus/ESP32Encoder) | 6.0.0, commit 6fb355c | own text like BSD with the acknowledgement above |
| [ESPAsyncWebServer](https://github.com/me-no-dev/ESPAsyncWebServer) | 3.6.0, commit ad3741d | LGPL-3.0 |
| [AsyncTCP](https://github.com/me-no-dev/AsyncTCP) | 3.3.2, commit ef448a8 | LGPL-3.0 |
| [Adafruit NeoPixel](https://github.com/adafruit/Adafruit_NeoPixel) | 1.16.0, commit 3a8bb92 | LGPL-3.0 |
| [ESPAsyncWiFiManager](https://github.com/DeltaEngine/ESPAsyncWiFiManager) | 0.31, commit 2e48d51 | MIT, Copyright 2015 tzapu |
| [STS_servos](https://github.com/DeltaEngine/STS_servos) | 1.2.1, commit ff8aa61 | MIT, Copyright 2022 Matthieu Vigne |
| [EspUsbHost](https://github.com/tanakamasayuki/EspUsbHost) | 2.11.2, commit 63e34cc | MIT, Copyright 2026 TANAKA Masayuki |
| [ArduinoJson](https://github.com/bblanchon/ArduinoJson) | 7.4.3 | MIT, Copyright Benoit Blanchon |

## Camera

| Part | Version | Licence |
|---|---|---|
| [ElegantOTA](https://github.com/ayushsharma82/ElegantOTA) | 3.1.7 | **AGPL-3.0** |
| [ESPAsyncWebServer](https://github.com/ESP32Async/ESPAsyncWebServer) | 3.12.1 | LGPL-3.0 |
| [AsyncTCP](https://github.com/ESP32Async/AsyncTCP) | 3.6.1 | LGPL-3.0 |
| [Adafruit NeoPixel](https://github.com/adafruit/Adafruit_NeoPixel) | 1.16.0 | LGPL-3.0 |
| [ArduinoJson](https://github.com/bblanchon/ArduinoJson) | 7.4.3 | MIT, Copyright Benoit Blanchon |
| `include/esp_now_hosted_rpc.h`, in this repository, from [esp-hosted-firmware](https://github.com/esphome/esp-hosted-firmware) | copied unchanged except for the origin in its head | Apache-2.0 |
| `src/esp_now_hosted_host.c`, `include/esp_now_hosted_host.h`, in this repository | | Apache-2.0, as their heads say |

## Both, from the Arduino framework 3.3.11

| Part | Licence |
|---|---|
| [Arduino core for the ESP32](https://github.com/espressif/arduino-esp32) with its libraries | LGPL-2.1 or later |
| [ESP-IDF](https://github.com/espressif/esp-idf) 5.5 | Apache-2.0, some parts have others |
| [ESP-Hosted](https://github.com/espressif/esp-hosted-mcu) (camera) | Apache-2.0 |
| [ESP-SR](https://github.com/espressif/esp-sr), speech recognition (camera) | Espressif MIT, only on chips of Espressif |
| [ESP-Video](https://github.com/espressif/esp-video-components) (camera) | Espressif MIT, only on chips of Espressif |

The pages with the API description load [Swagger UI](https://github.com/swagger-api/swagger-ui) 4.5.0 (Apache-2.0) from
unpkg.com, it is not part of the firmware.

## The voice

`Camera/include/audio_phrases.h` is made by `Camera/voice/phrases.py`. No part of the following is in the file but the
sound of the voice.

| Part | Licence |
|---|---|
| Voice [en_US-john-medium](https://huggingface.co/rhasspy/piper-voices/tree/main/en/en_US/john/medium) by Bryce Beattie, SHA-256 `789c6c875726e627ddee93d51d8727859abe9c091c3d141591f4b83c2072e988` | public domain, as its model card and [his page](https://brycebeattie.com/files/tts/) say |
| Its recordings, 12.5 hours from [LibriVox](https://librivox.org/pages/public-domain/) | public domain in the USA |
| Voice "Kristin" by the same author, from which it was trained on, 11.5 hours from LibriVox | public domain, the same page |
| Program [piper-tts](https://github.com/OHF-Voice/piper1-gpl) 1.9.2, only needed to make the phrases again | GPL-3.0 or later, it does not extend to the sound it makes |

Many other free voices are not free for this: they are trained from a voice whose recordings are for research only. Read
the model card, also the line about the training, before you take another one.

## Website, the tag detector

Not firmware: the camera page of the website finds tags with the files in `lukerobotarm.com/public/apriltag`. The texts
of the first two licences lie beside them. What the website takes from npm is named in `lukerobotarm.com/package.json`
and not listed here.

| Part | Version | Licence |
|---|---|---|
| [AprilTag](https://github.com/AprilRobotics/apriltag), built into `apriltag_wasm.wasm` | not recorded, built for the family tagCircle21h7 | BSD-2-Clause, Copyright 2013-2016 The Regents of The University of Michigan, text in `LICENSE-AprilTag.txt` |
| [apriltag-js-standalone](https://github.com/arenaxr/apriltag-js-standalone): its wrapper in `apriltag_wasm.wasm`, and `apriltag.js`, `video_process.js`, `index.html`, changed here | not recorded | BSD-3-Clause, Copyright 2020 The CONIX Research Center, text in `LICENSE-apriltag-js-standalone.txt` |
| `base64.js`, from the same project, there from a [gist](https://gist.github.com/enepomnyaschih/72c423f727d395eeaa09697058238727) | | MIT, Copyright 2020 Egor Nepomnyaschih, text in its head |
| `main.js` and `main.css`, from the same project, there from the [WebRTC samples](https://github.com/webrtc/samples) | | BSD-3-Clause, Copyright 2015 The WebRTC project authors, their heads say where the text is |

`apriltag_wasm.js` and the rest of `apriltag_wasm.wasm` are the runtime that
[Emscripten](https://github.com/emscripten-core/emscripten) adds when it builds them (MIT or University of
Illinois/NCSA, its C library musl is MIT). The example page in the folder loads
[Comlink](https://github.com/GoogleChromeLabs/comlink) (Apache-2.0) from unpkg.com, the camera page does not.

# LukeWeb

Logic for [lukerobotarm.com](../lukerobotarm.com/Readme.md) in Strict, built to WebAssembly (`strict build LukeWeb/LukeWeb.strict web`) on top of [Luke](../Luke/README.md).

Only the robot firmware knows the arm lengths (`/parameters`). No arm lengths are stored here.

| Type | What it does |
| --- | --- |
| `RobotPose` | reads `/position` motors, builds stop, home and Cartesian step motions |
| `RobotControl` | reads `/parameters` limits and `/status`, translates page commands to `/move` JSON |
| `Discovery` | validates `Luke-<id>.local`, private IPv4 and `/.well-known/luke` identity JSON |
| `Catalog` | catalog seed, price and joint normalization, currency formatting |
| `ShopPrice` | shop configurator quote calculation and itemized breakdown lines |
| `CameraDetection` | post-camera tag corner size, pinhole distance and pixel center offset |
| `VoiceCommand` | speech-recognition interim/final joining and command normalization |
| `AssemblyLogic` | assembly step anchors, WebSocket close notes, speech intent, live tool handling |
| `SpeechTidy` | speech transcript cleanup (`String@` stripping, spacing, punctuation) and joining |
| `AssemblyPrompt` | localized step hints, step index lookup, and assembly voice script lookup |
| `AssemblyScript` | verbatim assembly step prompt text lookup table |
| `LukeWeb` | JSON-line bridge (`Process.InputLine` / `logger.Log`) for the browser and parity tests |

Sound is not here: microphone downsampling, PCM16 bytes and voice resampling stay TypeScript on typed arrays in `lukerobotarm.com/src/assembly/pcm.ts`. As JSON text through this bridge one microphone buffer of 85 ms took 72 ms and 0.4 s of voice took 5 s; `scripts/parity-assembly.mjs` holds the time limit.

The page never asks this WASM for a stop: `lukerobotarm.com/src/robotHttp.ts` builds it in plain TypeScript, so that it works when the WASM is missing, late or broken. `npm run stop-check` in `lukerobotarm.com` runs the stop without the WASM and compares its `stops` and `isStop` with the ones here. An Error while answering one line is the answer `{"error":"<name>"}`, the next line is answered as usual. When the WASM does not load or fails, no page can be built: the site then shows a message with a button to load again and its own Stop, which reaches the connected robot or the one this browser talked to last (`npm run site-check`).

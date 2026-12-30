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
| `LukeWeb` | JSON-line bridge (`Process.InputLine` / `logger.Log`) for the browser and parity tests |

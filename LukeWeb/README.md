# LukeWeb

Logic for [lukerobotarm.com](../lukerobotarm.com/Readme.md) in Strict, built to WebAssembly (`strict build LukeWeb/LukeWeb.strict web`) on top of [Luke](../Luke/README.md).

Only the robot firmware knows the arm lengths (`/parameters`). No arm lengths are stored here.

| Type | What it does |
| --- | --- |
| `RobotPose` | reads `/position` motors, builds stop, home and Cartesian step motions |
| `RobotControl` | reads `/parameters` limits and `/status`, translates page commands to `/move` JSON |
| `Discovery` | validates `Luke-<id>.local`, private IPv4 and `/.well-known/luke` identity JSON |
| `LukeWeb` | JSON-line bridge (`Process.InputLine` / `logger.Log`) for the browser and parity tests |

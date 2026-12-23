# LukeControl

The control page of the robot arm Luke: an arm in 3D made of simple shapes, joint sliders, dragging the hand and a preview before each movement. It moves a simulated arm only and has no network code.

Built on [Luke](../Luke/README.md) and the [Delta Engine](https://github.com/strict-lang/DeltaEngine).

| Type | What it does |
| --- | --- |
| `ArmModel`, `Part`, `Shape` | the parts of the arm and their places, all sizes stand at the top of `ArmModel` |
| `Orbit` | the camera: turn, lift, zoom |
| `Grab` | drags the hand: on the hand it moves flat, on the handle above it up and down |
| `ControlState` | the wanted pose, its preview, move, stop, home |

# LukeControl

The control page of the robot arm Luke: an arm in 3D made of simple shapes, joint sliders, dragging the hand and a preview before each movement. It moves a simulated arm only and sends nothing to a robot.

With `?robot=/path` the page reads the lengths of the arm from `/path/parameters` on the same site every 5 seconds, so the drawn arm and its limits are those of the robot. Without an answer it uses the lengths of the simulated arm and says so.

Start it from the top folder of this repo, then open http://localhost:5173/#simulator:

    strict build LukeControl/LukeControl.strict web
    strict FakeRobot/FakeRobot.strict
    cd lukerobotarm.com
    npx vite --mode fake

Without the fake robot `npx vite` is enough. The website for visitors does not contain this page.

Built on [Luke](../Luke/README.md) and the [Delta Engine](https://github.com/strict-lang/DeltaEngine).

| Type | What it does |
| --- | --- |
| `ArmModel`, `Part`, `Shape` | the parts of the arm and their places, all sizes stand at the top of `ArmModel` |
| `Orbit` | the camera: turn, lift, zoom |
| `Grab` | drags the hand: on the hand it moves flat, on the handle above it up and down |
| `ControlState` | the lengths in use, the wanted pose, its preview, move, stop, home |

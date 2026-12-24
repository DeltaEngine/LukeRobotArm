# LukeControl

The control page of the robot arm Luke: an arm in 3D made of simple shapes, joint sliders, dragging the hand and a preview before each movement.

Without a robot it moves a simulated arm. Inside the website started with `--mode fake` it shows and moves the fake robot: `src/pages/Simulator.ts` owns the connection and hands over the pose and the values of `/parameters`, so the drawn arm has the lengths and joint limits of the robot. The page answers with the body for `/move`. Stop goes straight from the button to the robot.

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
| `Foresight` | the path and the time of a movement before it starts |
| `Program` | poses in a row, up to 16 commands, sent as one movement; the browser keeps it |
| `Session` | the simulated arm or the connected robot: what it reports, what is sent to it |

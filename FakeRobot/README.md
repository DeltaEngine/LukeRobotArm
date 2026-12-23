# Fake robot

A small HTTP server that answers like the robot, for work without a robot. It moves the simulated arm of `../Luke` and listens on 127.0.0.1 only.

Start both from the top folder of this repo:

    strict FakeRobot/FakeRobot.strict          the server on port 8147
    strict FakeRobot/Contract.strict           asks it everything in OpenApi.json and names each wrong answer

`OpenApi.json` is the API description 4.0.0. The contract test takes the paths, examples and schemas from it. It also checks refused limits, a full queue, a busy robot, a stalled motion and a lost connection. It takes about 6 seconds.

These paths exist only here, all with POST:

| Path | What happens |
|---|---|
| `/fake/reset` | everything back to the start |
| `/fake/lost/3` | no answer for 3 seconds, the arm goes on moving |
| `/fake/stall` | the base is blocked, so a motion that turns it fails after 2.5 seconds |
| `/fake/starting` | the robot is not ready yet |

Known differences from the robot: the motor names are those of the description, `/identify_gripper` always finds the three-axis gripper, `/calibrate_gripper` does nothing, and the text after "Malformed JSON" is always `InvalidInput`.

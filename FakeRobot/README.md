# Fake robot

A small HTTP server that answers like the robot, for work without a robot. It moves the simulated arm of `../Luke` and listens on 127.0.0.1 only.

Start both from the top folder of this repo:

    strict FakeRobot/FakeRobot.strict          the server on port 8147
    strict FakeRobot/Contract.strict           asks it everything in OpenApi.json and names each wrong answer

`OpenApi.json` is the API description 4.0.0, with the names of the wrist motors the robot really sends. The contract test takes the paths, examples and schemas from it. It also asks everything in `../Contract/Robot.json`, in all seven states, and checks refused limits, a full queue, a busy robot, a stalled motion and a lost connection. It lets the example of the description run from the home pose and sends paths to three places at five heights. It takes about 30 seconds.

These paths exist only here, all with POST:

| Path | What happens |
|---|---|
| `/fake/reset` | everything back to the start |
| `/fake/lost/3` | no answer for 3 seconds, the arm goes on moving |
| `/fake/stall` | the base is blocked, so a motion that turns it fails after 2.5 seconds |
| `/fake/starting` | the robot is not ready yet |
| `/fake/next` | from now on it answers like the coming API 5.0.0: `/connect`, `/disconnect`, `/stop`, `/release`, `stopped` and `release_needed` in `/status`, `jointLimits` in `/parameters`, `/.well-known/luke` |
| `/fake/waiting` | the coming API, and the robot waits for `/release` after a restart |
| `/fake/stalled` | the coming API, and the column needs `/release` before it moves again |

It starts with the API 4.0.0, `/fake/reset` goes back to it.

Known differences from the robot: a trajectory that starts above its `clearance_z` travels at the height of its start, as with API 5.0.0, while API 4.0.0 fails there, a stretched arm is drawn in on the way as far as the height needs, also as with API 5.0.0, `/identify_gripper` always finds the three-axis gripper, `/calibrate_gripper` does nothing, `Origin` is not looked at and the tokens are not random, and the text after "Malformed JSON" is always `InvalidInput`.

# Contract between the website and the robot

`Robot.json` holds questions with their answers for the HTTP API 4.1.0, grouped by the state the robot is in (`given`).
The website and the firmware are tested with this same file, so neither can change alone. The full description of the
API is `/swagger.json` on the robot. This file only holds what the Control page and the search for a robot use.

    npm run contract-check          in lukerobotarm.com: plays the answers to the page and compares what it sends

The contract test of `../FakeRobot` asks the fake robot the same questions, so work without a robot follows the contract too.
The test of the firmware asks the real program the same questions on the PC. It comes with the firmware 4.1.0.

## What both sides rely on

| Address | For |
|---|---|
| `GET /.well-known/luke` | finding the robot: which one it is, its own address, `ready`, `api` and `build` |
| `GET /status` | every second: `status`, `errors`, `stopped`, `release_needed` |
| `GET /position` | every second: motors, hand, column, running and waiting motions |
| `GET /parameters` | `movableZDistance` and `jointLimits`, once the robot is `Ready` |
| `POST /move` | all movements: a list of `commands` with a `description`, `mode` replaces or resumes the running one |
| `POST /stop`, `POST /release` | without a body |

- **Fields.** Every field of an answer is in the file. Numbers differ from robot to robot, only their type counts. The same
  goes for the texts named in `varies`. All other texts, for example the names of the motors, are fixed.
- **Errors.** 400: the request is wrong or cannot be done. 404: no such address. 409: not now, the same request can work later.
  500: the robot has failed. 400 is also the answer to a movement while the robot is still starting. The body is always
  `{"error": "..."}`. The page shows the text and never decides by it.
- **Release.** The page offers it when `release_needed` is true, and shows `errors` before anybody presses it.
- **Units.** Millimetres, degrees, percent. The column is `p`, the wrist `j3` to `j5`.
- **Time.** The page waits 3 seconds for an answer.

## Versions

- `api` is the version of the HTTP API and the same as in `/swagger.json`. New addresses or fields raise the second number. Nothing
  is removed or renamed and no field changes its meaning.
- The page does not compare `api`. It looks whether a field is there, so it also works with 4.0.0 (`../FakeRobot/OpenApi.json`).
- `version` in `/.well-known/luke` is the version of that answer and stays 1. A page does not accept another number.
- `build` names the exact firmware, for questions about a fault.

To change something, change this file first. The two tests then show what the page or the firmware still lacks.

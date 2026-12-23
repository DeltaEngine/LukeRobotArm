# Contract between the website and the robot

`Robot.json` holds questions with their answers for the HTTP API 5.0.0, grouped by the state the robot is in (`given`).
The website and the firmware are tested with this same file, so neither can change alone. The full description of the
API is `/swagger.json` on the robot. This file only holds what the Control page and the search for a robot use.

    npm run contract-check          in lukerobotarm.com: plays the answers to the page and compares what it sends

The contract test of `../FakeRobot` asks the fake robot the same questions, so work without a robot follows the contract too.
The test of the firmware asks the real program the same questions on the PC. It comes with the firmware that has the API 5.0.0.

Most questions are asked by a client that is connected. In a state with `"token": false` they come from somebody else.

## What both sides rely on

| Address | For |
|---|---|
| `GET /.well-known/luke` | finding the robot: which one it is, its own address, `ready`, `api` and `build` |
| `GET /status` | every second: `status`, `errors`, `stopped`, `release_needed`, `connected`, `connected_seconds`, `yours` |
| `GET /position` | every second: motors, hand, column, running and waiting motions |
| `GET /parameters` | `movableZDistance` and `jointLimits`, once the robot is `Ready` |
| `POST /move` | all movements: a list of `commands` with a `description`, `mode` replaces or resumes the running one |
| `POST /stop`, `POST /release` | without a body |
| `POST /connect`, `POST /disconnect` | begin and end the control of the robot, without a body |

- **Fields.** Every field of an answer is in the file. Numbers differ from robot to robot, only their type counts. The same
  goes for the texts named in `varies`. All other texts, for example the names of the motors, are fixed.
- **Errors.** 400: the request is wrong or cannot be done. 401: connect first. 403: this web page may not control the robot. 404: no such address. 409: not now, the same request can work later.
  500: the robot has failed. 400 is also the answer to a movement while the robot is still starting. The body is always
  `{"error": "..."}`. The page shows the text and never decides by it.
- **Release.** The page offers it when `release_needed` is true, and shows `errors` before anybody presses it.
- **Units.** Millimetres, degrees, percent. The column is `p`, the wrist `j3` to `j5`.
- **Time.** The page waits 3 seconds for an answer. It calls the robot lost after two calls in a row without one.

## One client at a time

- **Token.** `POST /connect` gives a random token to one client. Every call that changes something needs it in the header
  `Authorization: Bearer <token>`. It never belongs into an address or a log. Without the right one the answer is 401.
- **Everybody** may read, and everybody may call `/stop` at any time.
- **In use.** Everybody else gets 409 from `/connect`: the text says for how long the robot is in use, `in_use_seconds` as a number.
  Nobody hears who it is. The connected client gets its token again.
- **End.** With `/disconnect`, 5 minutes after the last call with the token (`expires_after_seconds`), and at every restart. Reading
  with the token counts as a call, and so do a running movement and an update.
- **Movements.** When the connection ends, the arm is halted in a controlled way and nothing waits any more. The next client can
  move at once. After `/stop` it needs `/release` as always. A client that disappears does not halt its movements: they go on to
  their end, and 5 minutes later the robot is free.
- **Web pages** can connect only from `https://lukerobotarm.com`, from `http://localhost` and `http://127.0.0.1` with any port, and
  from the pages of the robot itself. The browser names the page in `Origin`, others get 403. Programs send no `Origin` and may connect.
- **The page** connects with the first command, not before, so watching keeps nobody away. It sends the token with `/status` while
  somebody can see it. It asks for a new token once when it hears 401.

## Versions

- `api` is the version of the HTTP API and the same as in `/swagger.json`. New addresses or fields raise the second number. The first
  number rises when old programs have to change: since 5.0.0 they need the token. Nothing is removed or renamed.
- The page does not compare `api`. It looks whether a field is there, so it also works with 4.0.0 (`../FakeRobot/OpenApi.json`).
  `/connect` answers 404 there and no token is needed.
- `version` in `/.well-known/luke` is the version of that answer and stays 1. A page does not accept another number.
- `build` names the exact firmware, for questions about a fault.

To change something, change this file first. The two tests then show what the page or the firmware still lacks.

# Python examples for the robot arm Luke

**These programs were tried only against the simulated robot, never on a real arm. Start them slowly, with nobody near the arm and a hand at the power switch.** Every movement without its own speed runs at 30 percent. When a program did well on your arm, raise `speed` at the top of `lukepy/robot.py`.

They use the HTTP API 4.0.0 or 5.0.0 of the robot (`http://ADDRESS/swagger`). Since 5.0.0 only one client at a time can change something: the first movement connects, the end of the program lets go. The lengths of the arm always come from the robot (`GET /parameters`).

| File | What it does | Needs |
|---|---|---|
| `lukepy/robot.py` | move, joints, grip, color, status, wait | Python 3.8 |
| `lukepy/kinematics.py` | hand position from joints, a point seen from two camera places | numpy, opencv-python |
| `show_off.py` | one or more robots dance | |
| `pick_and_place.py` | takes a cube, puts it down in the drop area | |
| `clean_table.py` | takes every object and drops it at one place | |
| `chess_moves.py` | plays given moves on a real board, with captures, castling and en passant | |

    python show_off.py ADDRESS
    python pick_and_place.py ADDRESS 300 100
    python clean_table.py ADDRESS 300 100 250 -150
    python chess_moves.py ADDRESS 120 -127 0 e7e5 d2d4 e5d4

ADDRESS is the name or IP of the robot. Keep the space around the arm free before you start a movement.

Without a robot: start the fake robot in the top folder of the repo with `strict FakeRobot/FakeRobot.strict` and use `127.0.0.1:8147`. The tests run only against it: `python test_examples.py 127.0.0.1:8147`.

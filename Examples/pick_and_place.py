# Tried only against the simulated robot, never on a real arm. Start slowly, with a hand at the power switch.
"""Takes a cube and puts it down at a random place of the drop area, then goes back to the waiting place.
python pick_and_place.py ADDRESS X Y [--height 1] [--board A B C D E F]
X and Y are the place of the cube in mm. With --board they are its place on the board and the six values of your
own calibration turn them into robot places: x = A*X + B*Y + C, y = D*X + E*Y + F."""
import argparse
import random
from lukepy import Luke
from lukepy.robot import move, pick_and_place

WAITING = (193.5, 198.79, 150)
DROP_X, DROP_Y = (350, 400), (-40, 50)
CLEARANCE = 50


def on_board(x, y, board):
	a, b, c, d, e, f = board
	return a * x + b * y + c, d * x + e * y + f


def drop_place():
	return random.uniform(*DROP_X), random.uniform(*DROP_Y)


def throw_cube(robot, cube, height, drop):
	robot.set_rgb(255, 0, 0)
	robot.run(pick_and_place(cube, drop, height, CLEARANCE) + [move(*WAITING)], "Pick and place")
	robot.wait()
	robot.set_rgb(0, 255, 0)


if __name__ == "__main__":
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("address")
	parser.add_argument("x", type=float)
	parser.add_argument("y", type=float)
	parser.add_argument("--height", type=float, default=1)
	parser.add_argument("--board", type=float, nargs=6, default=(1, 0, 0, 0, 1, 0))
	arguments = parser.parse_args()
	cube = on_board(arguments.x, arguments.y, arguments.board)
	throw_cube(Luke(arguments.address), cube, arguments.height, drop_place())

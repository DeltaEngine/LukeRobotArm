# Tried only against the simulated robot, never on a real arm. Start slowly, with a hand at the power switch.
"""Clears a table: takes every object and drops it at one place.
python clean_table.py ADDRESS X Y [X Y ...] [--drop 0 350]   places in mm"""
import argparse
from lukepy import Luke
from lukepy.robot import grip, move

TABLE, LIFTED = 0, 150


def clean(robot, objects, drop):
	for spot in objects:
		robot.run([
			grip(100), move(*spot, LIFTED), move(*spot, TABLE), grip(0), move(*spot, LIFTED), move(*drop, LIFTED), grip(100)
		], "Clean table")
		robot.wait()


if __name__ == "__main__":
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("address")
	parser.add_argument("objects", type=float, nargs="+")
	parser.add_argument("--drop", type=float, nargs=2, default=(0, 350))
	arguments = parser.parse_args()
	numbers = arguments.objects
	if len(numbers) % 2:
		parser.error("each object needs X and Y")
	clean(Luke(arguments.address), list(zip(numbers[::2], numbers[1::2])), arguments.drop)

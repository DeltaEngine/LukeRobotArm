# Tried only against the simulated robot, never on a real arm. Start slowly, with a hand at the power switch.
"""One or more robots dance: python show_off.py ADDRESS [ADDRESS ...] [--rounds 1]"""
import argparse
from lukepy import Luke

SWINGS = [(150, 0, 0), (150, -90, 90), (150, 90, -90), (150, -90, 90), (150, 90, -90), (150, 0, 0)]
UP, DOWN = (350, 0, 0, 0, 0), (50, 0, 0, 0, 60)
PLACES = [(250, 100, 100), (250, -100, 250)]
NOD = [(150, 0, 0, 0, 0), (150, 0, 0, 0, 60)] * 2 + [(150, 0, 0, 0, 0)]


def dance(robots):
	def together(action):
		for index, robot in enumerate(robots):
			action(robot, index)
		for robot in robots:
			robot.wait()

	def color(*rgb, mode="solid"):
		for robot in robots:
			robot.set_rgb(*rgb, mode)

	color(255, 255, 255, mode="rgbw_fast")
	together(lambda robot, _: robot.move_robot_joints(150, 0, 0, 0, 0))
	color(0, 0, 255)
	for percent in (0, 60, 0, 60, 0):
		together(lambda robot, _: robot.grip(percent))
	color(255, 0, 0)
	for pose in SWINGS:
		together(lambda robot, _: robot.move_robot_joints(*pose))
	color(255, 255, 0)
	for turn in range(4):
		together(lambda robot, index: robot.move_robot_joints(*(UP if (turn + index) % 2 == 0 else DOWN)))
	for place in PLACES:
		together(lambda robot, _: robot.move_robot_cartesian(*place))
	for pose in NOD:
		together(lambda robot, _: robot.move_robot_joints(*pose))


if __name__ == "__main__":
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("address", nargs="+")
	parser.add_argument("--rounds", type=int, default=1)
	arguments = parser.parse_args()
	for _ in range(arguments.rounds):
		dance([Luke(address) for address in arguments.address])

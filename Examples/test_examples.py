# Tried only against the simulated robot, never on a real arm. Start slowly, with a hand at the power switch.
"""Tests against the fake robot on this computer: python test_examples.py 127.0.0.1:8147 [unittest options]
Start it first in the top folder with: strict FakeRobot/FakeRobot.strict"""
import math
import socket
import sys
import unittest
import urllib.request
import chess_moves
import clean_table
import pick_and_place
import show_off
from unittest import mock
from lukepy import Luke, LukeError
from lukepy.robot import joints, move

ADDRESS = "127.0.0.1:8147"
SLOW = Luke.speed
# The simulated arm may be fast
Luke.speed = 100


def fake(path):
	urllib.request.urlopen(urllib.request.Request(f"http://{ADDRESS}/fake/{path}", b""), timeout=5).read()


def change(**parameters):
	Luke(ADDRESS)._ask("/parameters", parameters)


class Robot(unittest.TestCase):
	def setUp(self):
		fake("reset")
		self.robot = Luke(ADDRESS)

	def hand(self):
		place = self.robot.position()["cartesian_mm"]
		return place["x"], place["y"], place["z"]

	def near(self, place, wanted, reach=1.0):
		self.assertLess(math.dist(place, wanted), reach, f"{place} is not {wanted}")


class LukePy(Robot):
	def test_slow_without_own_speed(self):
		self.assertEqual(SLOW, 30)
		self.robot.speed = SLOW
		self.robot.run([joints(j1=90), joints(j1=0, speed=60)])
		speed = self.robot.position()["current_motion"]["command"]["speedPercentage"]
		self.assertEqual(speed, SLOW)

	def test_only_one_client_moves(self):
		fake("next")
		other = Luke(ADDRESS)
		self.robot.move_robot_joints(j1=30)
		self.assertTrue(self.robot.status()["yours"])
		with self.assertRaisesRegex(LukeError, "In use for"):
			other.grip(50)
		other.stop()
		self.assertTrue(other.status()["stopped"])
		self.robot._ask("/release", {})
		self.robot.disconnect()
		other.grip(50)
		self.assertTrue(other.status()["yours"])

	def test_connects_again_after_a_restart(self):
		fake("next")
		self.robot.grip(50)
		fake("reset")
		fake("next")
		self.robot.grip(40)
		self.assertTrue(self.robot.status()["yours"])
		self.robot.wait()
		self.robot._leave()
		self.assertFalse(self.robot.status()["connected"])

	def test_takes_the_address_that_answers(self):
		port = ADDRESS.partition(":")[2]
		found = [(socket.AF_INET, socket.SOCK_STREAM, 0, "", (place, int(port))) for place in ("192.0.2.2", "192.0.2.3", "127.0.0.1")]  # 192.0.2.* belongs to nobody
		robot = Luke(f"luke.test:{port}")
		look_up = socket.getaddrinfo
		with mock.patch.object(socket, "getaddrinfo", lambda name, *rest: found if name == "luke.test" else look_up(name, *rest)):
			self.assertIn("status", robot.status())
		self.assertEqual(robot._place, ADDRESS)

	def test_move_waits_and_arrives(self):
		self.robot.move_robot_cartesian(200, 200, 100)
		self.assertTrue(self.robot.is_robot_moving())
		self.robot.wait()
		self.near(self.hand(), (200, 200, 100))

	def test_joints_left_out_stay(self):
		self.assertEqual(joints(p=100), {"type": "joints", "p": 100.0})
		self.robot.move_robot_joints(j1=30)
		self.robot.move_robot_joints(p=100, j5=20)
		self.robot.wait()
		position = self.robot.position()
		self.assertAlmostEqual(position["column_height_mm"], 100, delta=0.5)
		self.assertAlmostEqual(position["motors"][0]["angle"], 30, delta=0.5)

	def test_grip_and_color(self):
		self.robot.grip(60, torque=45)
		self.robot.wait()
		self.assertAlmostEqual(self.robot.position()["motors"][-1]["percent"], 60, delta=1)
		self.robot.set_rgb(1, 2, 3, "blink")
		self.assertEqual(self.robot.status()["color"], {"r": 1, "g": 2, "b": 3, "mode": "blink"})

	def test_refusal_has_the_reason_of_the_robot(self):
		with self.assertRaisesRegex(LukeError, "percent must be 0"):
			self.robot.grip(101)
		with self.assertRaisesRegex(LukeError, "/move"):
			self.robot.move_robot_cartesian(900, 0, 0)

	def test_a_hand_above_the_clearance_travels_at_its_height(self):
		self.robot.run([move(300, 100, 0, clearance_z=60)], "Low")
		self.robot.wait(20)
		self.assertAlmostEqual(self.robot.position()["cartesian_mm"]["z"], 0, delta=2)

	def test_clearance_below_the_target_names_both_heights(self):
		with self.assertRaisesRegex(LukeError, "clearance_z 60 must be at least target z 90"):
			self.robot.run([move(300, 100, 90, clearance_z=60)], "Low")

	def test_failed_motion_ends_the_wait(self):
		fake("stall")
		self.robot.move_robot_joints(j1=60)
		with self.assertRaises(LukeError):
			self.robot.wait(20)

	def test_no_answer(self):
		with self.assertRaisesRegex(LukeError, "No answer"):
			Luke("127.0.0.1:9", timeout=1).status()


class Kinematics(Robot):
	def setUp(self):
		try:
			from lukepy import kinematics
		except ImportError as error:
			self.skipTest(str(error))
		super().setUp()
		self.kinematics = kinematics

	def test_hand_with_the_lengths_of_the_robot(self):
		for lengths in ({}, {"armOneLength": 300, "armTwoLength": 190, "gripperHeight": 200}):
			if lengths:
				change(**lengths)
			self.robot.move_robot_joints(150, 30, 40)
			self.robot.wait()
			position = self.robot.position()
			base, arm = (motor["angle"] for motor in position["motors"][:2])
			pose = position["column_height_mm"], base, arm
			self.near(self.kinematics.hand_position(self.robot.parameters(), *pose), self.hand(), 0.01)

	def test_point_seen_from_two_places(self):
		extrinsics = {"offset_x": 20, "offset_y": -5, "offset_z": 3, "roll": 2, "pitch": -1}
		camera = self.kinematics.LukeKinematics(
			self.robot.parameters(), [[640, 0, 512], [0, 640, 384], [0, 0, 1]], [0.01, 0, 0, 0, 0], extrinsics)
		point, poses = (380, 20, 15), [(250, 25, -10), (250, -25, 10)]
		pixels = [self.pixel(camera, pose, point) for pose in poses]
		self.near(camera.triangulate(poses[0], pixels[0], poses[1], pixels[1]), point, 0.1)

	def pixel(self, camera, pose, point):
		import cv2
		import numpy
		place, rotation = camera.camera_pose(*pose)
		seen = (rotation.T @ (numpy.array(point, float) - place)).reshape(1, 1, 3)
		return cv2.projectPoints(seen, numpy.zeros(3), numpy.zeros(3), camera.intrinsics, camera.distortion)[0].reshape(2)


class Examples(Robot):
	def test_pick_and_place(self):
		self.assertEqual(pick_and_place.on_board(2, 3, (1, 0, 10, 0, 2, 0)), (12, 6))
		pick_and_place.throw_cube(self.robot, (300, 100), 1, pick_and_place.drop_place())
		self.near(self.hand(), pick_and_place.WAITING)

	def test_clean_table(self):
		clean_table.clean(self.robot, [(300, 100), (250, -150)], (0, 350))
		self.near(self.hand(), (0, 350, 150))

	def test_show_off(self):
		show_off.dance([self.robot])
		self.assertAlmostEqual(self.robot.position()["column_height_mm"], 150, delta=0.5)

	def test_chess(self):
		board = chess_moves.Board(120, -127, 0)
		chess_moves.play(self.robot, board, ["e7e5", "d2d4", "e5d4"])
		self.assertEqual((board.taken, board.pieces["d4"]), (1, "p"))
		self.near(self.hand()[:2], board.square("d4"))


class ChessRules(unittest.TestCase):
	def after(self, *moves):
		board = chess_moves.Board(0, 0, 0)
		return board, [board.play(move) for move in moves]

	def test_places(self):
		board = chess_moves.Board(10, 20, 90)
		self.assertEqual(board.square("a8"), (10, 20))
		self.assertAlmostEqual(math.dist(board.square("a8"), board.square("h1")), 7 * 36.25 * math.sqrt(2))

	def test_capture_needs_two_motions(self):
		board, motions = self.after("e2e4", "d7d5", "e4d5")
		self.assertEqual([len(each) for each in motions], [1, 1, 2])

	def test_en_passant(self):
		board, motions = self.after("e2e4", "a7a6", "e4e5", "d7d5", "e5d6")
		self.assertNotIn("d5", board.pieces)
		self.assertEqual((len(motions[-1]), board.taken), (2, 1))

	def test_castling_moves_the_rook(self):
		board, motions = self.after("g1f3", "g2g3", "f1g2", "e1g1")
		self.assertEqual((board.pieces["f1"], board.pieces["g1"], len(motions[-1])), ("r", "k", 2))


if __name__ == "__main__":
	if len(sys.argv) > 1 and ":" in sys.argv[1]:
		ADDRESS = sys.argv.pop(1)
	if not ADDRESS.startswith("127.0.0.1:"):
		sys.exit("The tests move the robot and change its lengths, so they only run against the fake robot")
	unittest.main()

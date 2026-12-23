# Tried only against the simulated robot, never on a real arm. Start slowly, with a hand at the power switch.
"""Where the hand and the camera are, and where an object seen in two pictures is.
All lengths come from Luke.parameters(). Needs numpy and opencv-python."""
import math
import cv2 as cv
import numpy as np

COLUMN_TILT = math.radians(20)


def hand_position(parameters, p, j1, j2):
	"""x, y and z of the hand in mm, the same as /position gives."""
	x, y, height = _flange(parameters, p, j1, j2)
	return x, y, height - parameters["gripperHeight"]


def _flange(parameters, p, j1, j2):
	column = parameters["leadScrewDistance"] + p
	arm_one = parameters["armOneLength"] - column * math.sin(COLUMN_TILT)
	first, both = math.radians(j1), math.radians(j1 + j2)
	x = arm_one * math.cos(first) + parameters["armTwoLength"] * math.cos(both)
	y = arm_one * math.sin(first) + parameters["armTwoLength"] * math.sin(both)
	return x, y, parameters["baseHeight"] + column * math.cos(COLUMN_TILT)


class LukeKinematics:
	"""The camera next to the hand. intrinsics and distortion are those of OpenCV, extrinsics is the answer of
	the camera to GET /extrinsics."""
	def __init__(self, parameters, intrinsics, distortion, extrinsics):
		self.parameters = parameters
		self.intrinsics = np.asarray(intrinsics, float)
		self.distortion = np.asarray(distortion, float)
		self.extrinsics = extrinsics

	def camera_pose(self, p, j1, j2):
		"""Place of the camera and its rotation, camera to robot."""
		x, y, height = _flange(self.parameters, p, j1, j2)
		turn = math.radians(j1 + j2)
		dx, dy = self.extrinsics["offset_x"], self.extrinsics["offset_y"]
		place = np.array([
			x + dx * math.cos(turn) - dy * math.sin(turn),
			y + dx * math.sin(turn) + dy * math.cos(turn),
			height - self.parameters["cameraHeight"] + self.extrinsics["offset_z"]
		])
		mount = _rotation(math.radians(self.extrinsics["roll"]), math.radians(self.extrinsics["pitch"]), 0)
		return place, _rotation(math.pi, 0, turn - math.pi / 2) @ mount

	def triangulate(self, joints_a, pixel_a, joints_b, pixel_b, widest_gap=70):
		"""x, y and z in mm of a point seen from two poses (p, j1, j2), None if the two views do not meet."""
		place_a, ray_a = self._ray(joints_a, pixel_a)
		place_b, ray_b = self._ray(joints_b, pixel_b)
		if ray_a @ ray_b > 0.9995:
			return None
		sides = np.column_stack((ray_a, -ray_b))
		(along_a, along_b), *_ = np.linalg.lstsq(sides, place_b - place_a, rcond=None)
		near_a, near_b = place_a + along_a * ray_a, place_b + along_b * ray_b
		if along_a <= 0 or along_b <= 0 or np.linalg.norm(near_a - near_b) > widest_gap:
			return None
		return tuple(float(value) for value in (near_a + near_b) / 2)

	def _ray(self, joints, pixel):
		place, rotation = self.camera_pose(*joints)
		seen = np.array([[pixel]], np.float64)
		u, v = cv.undistortPoints(seen, self.intrinsics, self.distortion).reshape(2)
		ray = rotation @ np.array([u, v, 1.0])
		return place, ray / np.linalg.norm(ray)


def _rotation(x, y, z):
	(sx, cx), (sy, cy), (sz, cz) = ((math.sin(angle), math.cos(angle)) for angle in (x, y, z))
	about_x = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
	about_y = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
	about_z = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
	return about_z @ about_y @ about_x

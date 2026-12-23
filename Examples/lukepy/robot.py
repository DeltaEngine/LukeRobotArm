# Tried only against the simulated robot, never on a real arm. Start slowly, with a hand at the power switch.
"""Talks to a Luke robot arm over its HTTP API 4.0.0. Needs nothing but Python."""
import json
import time
import urllib.error
import urllib.request


class LukeError(Exception):
	"""The robot refused a request, failed a motion or did not answer."""


class Luke:
	"""Percent for every movement without its own speed. Raise it when a program did well on your arm."""
	speed = 30

	def __init__(self, address, timeout=5):
		self.address = address
		self.timeout = timeout

	def status(self):
		return self._ask("/status")

	def position(self):
		return self._ask("/position")

	def parameters(self):
		"""Lengths in mm and speeds. Only the robot knows them, never write them into a program."""
		return self._ask("/parameters")

	def move_robot_cartesian(self, x, y, z, speed=None):
		return self.run([move(x, y, z, speed=speed)])

	def move_robot_joints(self, p=None, j1=None, j2=None, j3=None, j4=None, speed=None, j5=None):
		"""Column in mm and joints in degrees, those left out stay where they are."""
		return self.run([joints(p, j1, j2, j3, j4, j5, speed)])

	def grip(self, percent, torque=None):
		"""0 is closed, 100 is open. Torque in percent."""
		return self.run([grip(percent, torque)])

	def run(self, commands, description="", mode="queue"):
		"""Sends one motion of up to 16 commands. Returns at once, see wait."""
		commands = [command if command["type"] == "grip" else {"speedPercentage": self.speed, **command} for command in commands]
		return self._ask("/move", {"commands": commands, "description": description, "mode": mode})

	def is_robot_moving(self):
		"""True until every queued motion is finished. Raises LukeError if one failed."""
		current = self.position()["current_motion"]
		if current and current.get("state") == "Failed":
			raise LukeError("; ".join(self.status()["errors"]) or "The motion failed")
		return current is not None

	def wait(self, seconds=180):
		end = time.monotonic() + seconds
		while self.is_robot_moving():
			if time.monotonic() > end:
				raise LukeError(f"Still moving after {seconds} seconds")
			time.sleep(0.05)

	def set_rgb(self, r, g, b, mode="solid"):
		self._ask("/color", {"r": r, "g": g, "b": b, "mode": mode})

	def _ask(self, path, body=None):
		data = None if body is None else json.dumps(body).encode()
		request = urllib.request.Request(f"http://{self.address}{path}", data, {"Content-Type": "application/json"})
		try:
			with urllib.request.urlopen(request, timeout=self.timeout) as answer:
				text = answer.read()
		except urllib.error.HTTPError as error:
			raise LukeError(f"{path}: {_reason(error)}") from None
		except OSError as error:
			raise LukeError(f"No answer from {self.address}{path}: {error}") from None
		return json.loads(text) if text else None


def move(x, y, z, clearance_z=None, speed=None):
	"""To a place in mm. With clearance_z the hand is lifted to it first, so it must not be higher than that already."""
	kind = "move" if clearance_z is None else "trajectory"
	return _command(kind, x=x, y=y, z=z, clearance_z=clearance_z, speedPercentage=speed)


def joints(p=None, j1=None, j2=None, j3=None, j4=None, j5=None, speed=None):
	return _command("joints", p=p, j1=j1, j2=j2, j3=j3, j4=j4, j5=j5, speedPercentage=speed)


def grip(percent, torque=None):
	return _command("grip", percent=percent, torque=torque)


def pick_and_place(start, end, height, clearance_z, opened=40, closed=10):
	"""Commands that take an object at start and put it down at end, both (x, y) in mm."""
	return [
		grip(opened), move(*start, clearance_z), move(*start, height),
		grip(closed), move(*end, height, clearance_z),
		grip(opened), move(*end, clearance_z)
	]


def _command(kind, **values):
	return {"type": kind, **{name: float(value) for name, value in values.items() if value is not None}}


def _reason(error):
	text = error.read().decode(errors="replace")
	try:
		return json.loads(text)["error"]
	except (ValueError, KeyError, TypeError):
		return f"HTTP {error.code} {text}"

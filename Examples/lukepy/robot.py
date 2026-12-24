# Tried only against the simulated robot, never on a real arm. Start slowly, with a hand at the power switch.
"""Talks to a Luke robot arm over its HTTP API 4.0.0 or 5.0.0. Needs nothing but Python."""
import atexit
import json
import queue
import socket
import threading
import time
import urllib.error
import urllib.request


class LukeError(Exception):
	"""The robot refused a request, failed a motion or did not answer."""
	def __init__(self, text, status=0):
		super().__init__(text)
		self.status = status


class Luke:
	"""Percent for every movement without its own speed. Raise it when a program did well on your arm."""
	speed = 30

	def __init__(self, address, timeout=5):
		self.address = address
		self.timeout = timeout
		self._place = None
		self._token = None
		atexit.register(self._leave)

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

	def stop(self):
		"""Halts everything at once, works for everybody. Afterwards the robot needs /release. Since API 5.0.0."""
		return self._send("/stop", {})

	def disconnect(self):
		"""Lets others use the robot. A running movement is halted, so wait first."""
		if self._token:
			self._send("/disconnect", {})
		self._token = None

	def _leave(self):
		"""At the end of the program. A movement that still runs goes on, then the robot becomes free after 5 minutes."""
		try:
			if self._token and not self.position()["current_motion"]:
				self.disconnect()
		except LukeError:
			pass

	def _connect(self):
		"""Only one client at a time may change something. An older robot knows no /connect and needs no token."""
		if self._token is not None:
			return
		try:
			self._token = self._send("/connect", {})["token"]
		except LukeError as error:
			if error.status != 404:
				raise
			self._token = ""

	def _ask(self, path, body=None):
		if body is None:
			return self._send(path)
		self._connect()
		try:
			return self._send(path, body)
		except LukeError as error:
			if error.status != 401:
				raise
		# The robot has started again or was free for a while.
		self._token = None
		self._connect()
		return self._send(path, body)

	def _send(self, path, body=None):
		data = None if body is None else json.dumps(body).encode()
		self._place = self._place or _answering(self.address, self.timeout)
		headers = {"Content-Type": "application/json", **({"Authorization": f"Bearer {self._token}"} if self._token else {})}
		request = urllib.request.Request(f"http://{self._place}{path}", data, headers)
		try:
			with urllib.request.urlopen(request, timeout=self.timeout) as answer:
				text = answer.read()
		except urllib.error.HTTPError as error:
			raise LukeError(f"{path}: {_reason(error)}", error.code) from None
		except OSError as error:
			self._place = None
			raise LukeError(f"No answer from {self.address}{path}: {error}") from None
		return json.loads(text) if text else None


def _answering(address, timeout):
	"""luke.local can give several addresses, also of robots that are off. Tries all at once, the first that answers is taken."""
	name, _, port = address.partition(":")
	try:
		places = sorted({found[4][0] for found in socket.getaddrinfo(name, port or 80, socket.AF_INET, socket.SOCK_STREAM)})
	except OSError:
		return address
	if len(places) < 2:
		return address
	answers = queue.Queue()

	def attempt(place):
		try:
			socket.create_connection((place, port or 80), timeout).close()
			answers.put(place)
		except OSError:
			pass

	for place in places:
		threading.Thread(target=attempt, args=(place,), daemon=True).start()
	try:
		return answers.get(timeout=timeout) + (f":{port}" if port else "")
	except queue.Empty:
		return address


def move(x, y, z, clearance_z=None, speed=None):
	"""To a place in mm. With clearance_z the hand is lifted to it first. Robots with API 4 refuse it when the hand is higher already."""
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

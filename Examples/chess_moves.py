# Tried only against the simulated robot, never on a real arm. Start slowly, with a hand at the power switch.
"""Plays chess moves on a real board, from the first position of a game.
python chess_moves.py ADDRESS ORIGIN_X ORIGIN_Y ANGLE MOVE [MOVE ...]
The origin is the middle of a8 in mm, the angle turns the board, a move is written like e2e4.
Taken pieces go to a place beside the h file. Castling moves the rook too, a promoted pawn stays a pawn."""
import argparse
import math
from lukepy import Luke
from lukepy.robot import pick_and_place

SQUARE = 36.25
HEIGHTS = {"p": 15, "r": 15, "n": 15, "b": 20, "q": 25, "k": 30}
ROOKS = {"g1": ("h1", "f1"), "c1": ("a1", "d1"), "g8": ("h8", "f8"), "c8": ("a8", "d8")}
SPARE = 50


class Board:
	def __init__(self, x, y, angle):
		self.x, self.y, self.angle = x, y, math.radians(angle)
		self.pieces = {file + rank: kind for rank, kinds in (("1", "rnbqkbnr"), ("2", "p" * 8), ("7", "p" * 8),
			("8", "rnbqkbnr")) for file, kind in zip("abcdefgh", kinds)}
		self.taken = 0

	def place(self, file, row):
		"""Middle of a square in mm: file 0 is a, row 0 is rank 8."""
		along, across = row * SQUARE, file * SQUARE
		return (self.x + along * math.cos(self.angle) - across * math.sin(self.angle),
			self.y + across * math.cos(self.angle) + along * math.sin(self.angle))

	def square(self, name):
		return self.place("abcdefgh".index(name[0]), 8 - int(name[1]))

	def play(self, move):
		"""The motions of one move, each a list of commands."""
		start, end = move[:2], move[2:4]
		kind = self.pieces[start]
		motions = []
		is_en_passant = kind == "p" and start[0] != end[0] and end not in self.pieces
		target = end[0] + start[1] if is_en_passant else end
		if target in self.pieces:
			motions.append(self.carry(target, self.place(8.5 + self.taken // 8, self.taken % 8)))
			del self.pieces[target]
			self.taken += 1
		motions.append(self.carry(start, self.square(end)))
		self.pieces[end] = self.pieces.pop(start)
		if kind == "k" and abs(ord(start[0]) - ord(end[0])) == 2:
			rook, beside = ROOKS[end]
			motions.append(self.carry(rook, self.square(beside)))
			self.pieces[beside] = self.pieces.pop(rook)
		return motions

	def carry(self, start, end):
		"""Lifted over the highest piece on the board."""
		height = HEIGHTS[self.pieces[start]]
		clearance = height + max(HEIGHTS[kind] for kind in self.pieces.values()) + SPARE
		return pick_and_place(self.square(start), end, height, clearance)


def play(robot, board, moves):
	for move in moves:
		for commands in board.play(move):
			robot.run(commands, f"Chess {move}")
		robot.wait()


if __name__ == "__main__":
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("address")
	parser.add_argument("x", type=float)
	parser.add_argument("y", type=float)
	parser.add_argument("angle", type=float)
	parser.add_argument("moves", nargs="+")
	arguments = parser.parse_args()
	play(Luke(arguments.address), Board(arguments.x, arguments.y, arguments.angle), arguments.moves)

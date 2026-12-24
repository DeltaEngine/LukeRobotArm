#pragma once
#include <cstdint>
#include <cstring>
#include <cmath>
#include <initializer_list>
namespace lukeRobot
{
	enum class MotionMode
	{
		Queue,
		Replace,
		Wait,
		Resume
	};
	enum class CommandType
	{
		Move,
		Linear,
		Trajectory,
		Joints,
		Gamepad,
		Grip
	};
	enum class MotionState
	{
		Queued,
		Running,
		Succeeded,
		Failed,
		Cancelled
	};
	inline const char *motionStateName(MotionState state)
	{
		switch (state)
		{
		case MotionState::Queued:
			return "Queued";
		case MotionState::Running:
			return "Running";
		case MotionState::Succeeded:
			return "Succeeded";
		case MotionState::Failed:
			return "Failed";
		default:
			return "Cancelled";
		}
	}
	inline const char *motorName(unsigned id)
	{
		static const char *names[] = {
			"Base", "Arm", "Wrist roll", "Wrist pitch", "Wrist yaw", "Gripper"};
		return id >= 1 && id <= 6 ? names[id - 1] : "Motor";
	}
	inline const char *commandTypeName(CommandType type)
	{
		switch (type)
		{
		case CommandType::Move:
			return "move";
		case CommandType::Trajectory:
			return "trajectory";
		case CommandType::Joints:
			return "joints";
		case CommandType::Linear:
			return "linear";
		case CommandType::Gamepad:
			return "gamepad";
		default:
			return "grip";
		}
	}
	struct Command
	{
		CommandType type = CommandType::Move;
		float x = 0, y = 0, z = 0, clearance_z = 80, speed = 65, percent = 0, p = NAN;
		float angles[5] = {};
		uint8_t jointMask = 0;
		float torque = 45;
		static Command move(float targetX, float targetY, float targetZ, float speed = 65)
		{
			Command command;
			command.x = targetX;
			command.y = targetY;
			command.z = targetZ;
			command.speed = speed;
			return command;
		}
		static Command trajectory(
			float targetX, float targetY, float targetZ, float clearance = 80, float speed = 65)
		{
			auto command = move(targetX, targetY, targetZ, speed);
			command.type = CommandType::Trajectory;
			command.clearance_z = clearance;
			return command;
		}
		static Command grip(float percent, float torque = 45)
		{
			Command command;
			command.type = CommandType::Grip;
			command.percent = percent;
			command.torque = torque;
			return command;
		}
		static Command joints(
			std::initializer_list<float> angles, float column = NAN, float speed = 65)
		{
			Command command;
			command.type = CommandType::Joints;
			command.p = column;
			command.speed = speed;
			unsigned index = 0;
			for (float angle : angles)
			{
				if (index >= 5)
				{
					command.jointMask = 255;
					break;
				}
				command.angles[index] = angle;
				command.jointMask |= 1 << index++;
			}
			return command;
		}
		static Command gamepad(float x, float y, float z, float base, float arm,
			float roll, float pitch, float yaw, float grip, float speed = 65, bool cartesian = true)
		{
			Command command;
			command.type = CommandType::Gamepad;
			command.x = x;
			command.y = y;
			command.z = z;
			command.angles[0] = base;
			command.angles[1] = arm;
			command.angles[2] = roll;
			command.angles[3] = pitch;
			command.angles[4] = yaw;
			command.percent = grip;
			command.speed = speed;
			command.jointMask = cartesian ? 1 : 0;
			return command;
		}
	};
	inline int servoTorque(float percent) { return int(std::lround(percent * 10)); }
	inline float motionProgress(float progress)
	{
		progress = progress < 0 ? 0 : progress > 1 ? 1 : progress;
		return progress * progress * progress * (10 + progress * (-15 + 6 * progress));
	}
	// A hand that is already higher than the clearance stays at its height, higher is always clear.
	inline float travelHeight(const Command &command, float startZ)
	{
		return startZ > command.clearance_z ? startZ : command.clearance_z;
	}
	inline Command trajectoryTarget(
		const Command &command, float startX, float startY, float startZ, float progress)
	{
		const float height = travelHeight(command, startZ);
		auto target = Command::move(startX + (command.x - startX) * motionProgress(progress),
			startY + (command.y - startY) * motionProgress(progress), height,
			command.speed);
		if (progress < 0.25f)
			target.z = startZ + (height - startZ) * motionProgress(progress * 4);
		else if (progress > 0.75f)
			target.z = height +
				(command.z - height) * motionProgress((progress - .75f) * 4);
		return target;
	}
	struct Motion
	{
		static constexpr unsigned MaxCommands = 16;
		char description[97] = {};
		Command commands[MaxCommands];
		unsigned count = 0;
		Motion() = default;
		Motion(const char *text, std::initializer_list<Command> list)
		{
			if (text)
			{
				std::strncpy(description, text, sizeof(description) - 1);
			}
			for (const auto &command : list)
			{
				if (count >= MaxCommands)
				{
					count = MaxCommands + 1;
					break;
				}
				commands[count++] = command;
			}
		}
	};
	struct MotionResult
	{
		uint32_t id = 0;
		MotionState state = MotionState::Queued;
		int code = 200;
		char error[128] = {};
		explicit operator bool() const
		{
			return code == 200 && state != MotionState::Failed && state != MotionState::Cancelled;
		}
	};
	// ponytail: bounded FIFO shifts at most 16 entries; use a ring buffer if capacity grows.
	struct MotionQueue
	{
		static constexpr unsigned Capacity = 16;
		struct Item
		{
			Motion motion;
			MotionResult result;
			unsigned command_index = 0;
			uint32_t issued_at_ms = 0;
			void *waiter = nullptr;
		};
		Item items[Capacity];
		unsigned count = 0;
		uint32_t nextId = 1;
		bool push(const Motion &motion, void *waiter = nullptr, uint32_t issuedAt = 0)
		{
			if (count == Capacity) return false;
			auto &item = items[count++];
			item = {};
			item.motion = motion;
			item.result.id = nextId++;
			item.waiter = waiter;
			item.issued_at_ms = issuedAt;
			return true;
		}
		void pop()
		{
			for (unsigned index = 1; index < count; ++index) items[index - 1] = items[index];
			if (count) --count;
		}
	};
} // namespace lukeRobot

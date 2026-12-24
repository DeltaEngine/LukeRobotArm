// Prints reference values of the robot firmware in Server/Robot as CSV, see Build.sh.
// The firmware files are compiled as they are, only the Arduino parts around them are replaced.
#include <algorithm>
#include <cstdio>
#include <vector>
#include "constants.h"
#include "kinematics.h"
#include "motion.h"
namespace lukeRobot
{
	using namespace Constants;
	Parameters::Parameters() {}
	static bool rejectCommand(char *error, size_t size, const char *reason)
	{
		snprintf(error, size, "%s", reason);
		return false;
	}
	struct Luke
	{
		struct { bool calibServos = true; struct { int minPosition = 20, maxPosition = 4096, centerPosition = 2058; } servoInfo[6]; } _servo;
		Parameters parameters;
		Kinematics _kinematics{&parameters};
		bool _armPositive = true;
		JointParameters _commandedJoints{};
		struct { float leadScrewDisplacement = 185; } _dcMotor;
		float _targetColumn = 0, _angles[2] = {};
		void setAngleTarget(unsigned index, float angle) { _angles[index] = angle; }
		bool prepareCartesianTargets(const Command &command, char *error, size_t size);
		Luke() { _servo.servoInfo[0].centerPosition += SERVO_CALIBRATION_CONST * 2; }
		bool isMotorDetected(byte) const { return true; }
		bool columnAvailable(bool) const { return true; }
		const char *columnError() const { return ""; }
		bool isJointAngleValid(byte id, float angle) const;
		bool validateJoints(const Command &command, JointParameters &joints, Coordinates &pose,
			bool includePending, char *error, size_t size);
		float reachableHeight(float z);
		bool isReachable(float x, float y, float z);
		Command pathPoint(const Command &command, const Coordinates &start, float progress);
		bool validateCartesian(const Command &command, JointParameters &joints, Coordinates &pose,
			bool checkPath, bool includePending, char *error, size_t size);
	};
#include "Validation.inc"
	static uint32_t duration(const Command &command, const Coordinates &_trajectoryStart)
	{
		uint32_t _trajectoryDuration;
#include "Duration.inc"
		return _trajectoryDuration;
	}
}
using namespace lukeRobot;
static Luke luke;
static void print(const char *kind, std::vector<float> values)
{
	printf("%s", kind);
	for (float value : values) printf(",%.9g", value);
	printf("\n");
}
static void solve(float x, float y, float z, bool positive)
{
	float askedX = x, askedY = y, askedZ = z;
	auto joints = luke._kinematics.inverseKinematics(x, y, z, 0, 0, 0, 0, positive);
	if (!joints.valid) joints = {};
	print("Solve", {askedX, askedY, askedZ, float(positive), float(joints.valid), joints.thetaOne,
		joints.thetaTwo, joints.displacementZ});
}
static void forwardAndBack(float base, float arm, float column)
{
	auto pose = luke._kinematics.forwardKinematics(base, arm, column);
	print("Forward", {base, arm, column, pose.x, pose.y, pose.z});
	solve(pose.x, pose.y, pose.z, arm >= 0);
}
static void curve(const Command &command, const Coordinates &start)
{
	for (float progress : {0.f, .1f, .25f, .4f, .5f, .75f, .9f, 1.f})
	{
		auto target = trajectoryTarget(command, start.x, start.y, start.z, progress);
		print("Curve", {start.x, start.y, start.z, command.x, command.y, command.z, command.clearance_z,
			progress, target.x, target.y, target.z});
	}
	print("Duration", {start.x, start.y, start.z, command.x, command.y, command.z, command.clearance_z,
		command.speed, float(duration(command, start))});
}
static void accept(float base, float arm, float column, const Command &command)
{
	JointParameters joints{};
	joints.thetaOne = base;
	joints.thetaTwo = arm;
	joints.displacementZ = column;
	luke._armPositive = arm >= 0;
	auto pose = luke._kinematics.forwardKinematics(base, arm, column);
	char error[128] = {};
	const bool valid = luke.validateCartesian(command, joints, pose, true, false, error, sizeof(error));
	if (!valid) joints = {};
	print(command.type == CommandType::Trajectory ? "Follow" : "Accept", {base, arm, column, command.x, command.y, command.z,
		command.type == CommandType::Trajectory ? command.clearance_z : -1000, float(valid), joints.thetaOne,
		joints.thetaTwo, joints.displacementZ});
}
static void execute(float base, float arm, float column, const Command &command)
{
	luke._commandedJoints.thetaOne = base;
	luke._commandedJoints.thetaTwo = arm;
	luke._commandedJoints.displacementZ = column;
	luke._armPositive = arm >= 0;
	char error[128] = {};
	const bool valid = luke.prepareCartesianTargets(command, error, sizeof(error));
	print("Execute", {base, arm, column, command.x, command.y, command.z, float(valid), luke._angles[0],
		luke._angles[1], luke._targetColumn});
}
int main()
{
	for (float column : {0.f, 92.5f, 185.f, 277.5f, 370.f})
		for (float base = -170; base <= 170; base += 34)
			for (float arm = -168; arm <= 168; arm += 48) forwardAndBack(base, arm, column);
	for (float z = -60; z <= 360; z += 70)
		for (float x = -480; x <= 480; x += 160)
			for (float y = -480; y <= 480; y += 160)
			{
				solve(x, y, z, true);
				solve(x, y, z, false);
				auto near = luke._kinematics.validateCartesian({x, y, z});
				print("Nearest", {x, y, z, near.x, near.y, near.z});
			}
	for (float progress = -.1f; progress <= 1.1f; progress += .05f)
		print("Progress", {progress, motionProgress(progress)});
	const Coordinates start = {300, -120, 40};
	for (float x : {-250.f, 100.f, 320.f})
		for (float clearance : {40.f, 120.f, 300.f})
			for (float speed : {1.f, 65.f, 100.f})
				curve(Command::trajectory(x, 210, 25, clearance, speed), start);
	for (float arm : {-120.f, 0.f, 75.f})
		for (float base : {-90.f, 20.f})
			for (float x = -400; x <= 400; x += 160)
				for (float y = -400; y <= 400; y += 200)
				{
					accept(base, arm, 185, Command::move(x, y, 60));
					if (base > 0) accept(base, arm, 185, Command::trajectory(x, y, 60, 200));
				}
	for (float x : {-300.f, 100.f, 300.f, 380.f})
		for (float clearance : {155.f, 200.f, 300.f}) accept(0, 0, 185, Command::trajectory(x, 50, 100, clearance));
	for (float clearance : {80.f, 137.f, 150.f, 200.f, 300.f})
	{
		accept(0, 0, 185, Command::trajectory(300, 200, 10, clearance));
		accept(0, 0, 185, Command::trajectory(-200, 100, 20, clearance));
		accept(0, 0, 185, Command::trajectory(300, 0, 50, clearance));
	}
	execute(30, 60, 185, Command::move(200, 200, 100));
	execute(30, 60, 185, Command::move(900, 0, 100));
	execute(30, 60, 185, Command::move(200, 200, 900));
	for (unsigned id = 1; id <= 6; ++id)
		for (float angle = -280; angle <= 200; angle += 7.5f)
			print("Limit", {float(id), angle, float(luke.isJointAngleValid(id, angle))});
}

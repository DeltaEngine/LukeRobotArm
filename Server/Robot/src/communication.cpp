#include "debug.h"
#include "communication.h"
#include "setup.h"
#include "Luke.h"
#include "parameterConfig.h"
#include "UpdatePage.h"
String inputString = "";
namespace lukeRobot
{
	void Luke::increDecreValue(char str, String &inputString, int sign)
	{
		float variable = 0;
		int index = inputString.indexOf(str);
		if (index != -1)
		{
			float value = inputString.substring(index + 1).toFloat();
			if (value > 0)
			{
				variable += sign * value;
			}
			else
			{
				variable += sign * 10;
			}
			switch (str)
			{
				case 'u':
				case 'd':
					luke.move(_measuredCartesian.x, _measuredCartesian.y, _measuredCartesian.z + variable, 65, lukeRobot::MotionMode::Replace);
					break;
				case 'f':
				case 'b':
					luke.move(_measuredCartesian.x + variable, _measuredCartesian.y, _measuredCartesian.z, 65, lukeRobot::MotionMode::Replace);
					break;
				case 'r':
				case 'l':
					luke.move(_measuredCartesian.x, _measuredCartesian.y + variable, _measuredCartesian.z, 65, lukeRobot::MotionMode::Replace);
					break;
				default:
					break;
			}
		}
	}

	void Luke::changeValue(String &inputString)
	{
		int aIndex = inputString.indexOf('a');
		if (aIndex != -1 && inputString.indexOf("acc") == -1 &&
			inputString.indexOf("save") == -1)
    	{
        byte id = inputString.charAt(aIndex + 1) - '0';
        float angle = inputString.substring(aIndex + 2).toFloat();
        if (id < 1 || id > 5)
        {
					Serial.println("Joint ID must be 1..5");
					return;
        }
			lukeRobot::Command command;
			command.type = lukeRobot::CommandType::Joints;
			command.jointMask = 1 << (id - 1);
			command.angles[id - 1] = angle;
			luke.moveJoints(command, lukeRobot::MotionMode::Replace);
		}
		int xIdx = inputString.indexOf('x');
    int yIdx = inputString.indexOf('y');
    int zIdx = inputString.indexOf('z');
		float x = 0, y = 0, z = 0;
    if (xIdx != -1 || yIdx != -1 || zIdx != -1)
		{
			if (xIdx != -1) x = inputString.substring(xIdx + 1).toFloat();
      if (yIdx != -1) y = inputString.substring(yIdx + 1).toFloat();
      if (zIdx != -1) z = inputString.substring(zIdx + 1).toFloat();
			if (x==0) x = _measuredCartesian.x;
			if (y==0) y = _measuredCartesian.y;
			if (z==0) z = _measuredCartesian.z;
      DebugPrint("Moving to X: %.2f  Y: %.2f  Z: %.2f\n", x, y, z);
			luke.move(x, y, z, 65, lukeRobot::MotionMode::Replace);
		}
	}
}
static void updateSerialParameter(
	const char *name, lukeRobot::Parameters::RobotParam parameter, const char *replacement)
{
	int index = inputString.indexOf(name);
	if (index == -1) return;
	luke.parameters.updateParameters(
		parameter, inputString.substring(index + strlen(name)).toFloat());
	inputString.replace(name, replacement);
}

static void processSerialSettings()
{
	using Parameter = lukeRobot::Parameters::RobotParam;
	if (inputString.indexOf("restart") != -1) ESP.restart();
	updateSerialParameter("speeddc", Parameter::DC_SPEED_FACTOR, "     ");
	updateSerialParameter("speed", Parameter::TARGET_VELOCITY_STEPS, "     ");
	updateSerialParameter("acc", Parameter::TARGET_ACCELERATION, "   ");
	if (inputString.indexOf("save") != -1)
	{
		luke.parameters.saveParameters();
		inputString.replace("save", "    ");
	}
}

static void processSerialMovement()
{
	luke.changeValue(inputString);
	luke.increDecreValue('u', inputString, 1);
	luke.increDecreValue('d', inputString, -1);
	luke.increDecreValue('f', inputString, 1);
	luke.increDecreValue('b', inputString, -1);
	luke.increDecreValue('r', inputString, -1);
	luke.increDecreValue('l', inputString, 1);
}

static void processSerialGrip()
{
	int index = inputString.indexOf('g');
	if (index == -1) return;
	int percent = inputString.substring(index + 1).toInt();
	if (percent <= 0)
	{
		luke.grip(0, lukeRobot::MotionMode::Replace);
		return;
	}
	int torqueIndex = inputString.indexOf('p');
	int torque = inputString.substring(torqueIndex + 1).toInt();
	luke.grip(percent, lukeRobot::MotionMode::Replace, torque > 0 ? torque : 45);
}

void readSerialMonitor()
{
	while (Serial.available())
	{
		char input = Serial.read();
		if (input != '\n')
		{
			inputString += input;
			continue;
		}
		DebugPrint("Received Command: %s\n", inputString.c_str());
		inputString.trim();
		inputString.toLowerCase();
		if (UpdatePage::command(inputString))
		{
			inputString = "";
			continue;
		}
		processSerialSettings();
		processSerialMovement();
		processSerialGrip();
		inputString = "";
	}
}

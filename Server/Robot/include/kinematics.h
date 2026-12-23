#pragma once
#include "parameterConfig.h"
namespace lukeRobot
{
	struct Coordinates
	{
		float x;
		float y;
		float z;
	};
	struct JointParameters
	{
		float thetaOne;
		float thetaTwo;
		float displacementZ;
		bool zDirection;
		bool valid;
	};
	class Kinematics
	{
	private:
		const Parameters *_params;
		JointParameters solveJoints(float targetX, float targetY, float targetZ, bool _armPositive = true);
	public:
		Kinematics(const Parameters *params) : _params(params) {}
		Coordinates forwardKinematics(
			float armOneDegree, float armTwoDegree, float leadScrewDisplacement);
		JointParameters inverseKinematics(float &requiredX, float &requiredY, float &requiredZ,
			float thetaOne, float thetaTwo, float displacementZ, float leadScrewDisplacement,
			bool _armPositive = true);
		float currentZ(float leadScrewDisplacement);
		Coordinates validateCartesian(Coordinates target);
	};
} // namespace lukeRobot

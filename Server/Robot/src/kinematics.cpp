#include "constants.h"
#include "kinematics.h"
namespace lukeRobot
{
	using namespace Constants;
	static float normalizeAngleDeg(float angle)
	{
		while (angle > 180.0f) angle -= 360.0f;
		while (angle <= -180.0f) angle += 360.0f;
		return angle;
	}

	Coordinates Kinematics::validateCartesian(Coordinates target)
	{
		const float cos20 = cos(20 * PI / 180);
		const float sin20 = sin(20 * PI / 180);
		float displacementZ =
			((target.z - _params->baseHeight + _params->gripperHeight) / cos20) - _params->leadScrewDistance;
		const auto length = _params->armOneLength -
		(_params->leadScrewDistance + displacementZ) * sin20;
		float cosine = (sq(target.x) + sq(target.y) - sq(length) - sq(_params->armTwoLength)) /
			(2.0f * length * _params->armTwoLength);
		if (cosine < -0.999f || cosine > 0.999f)
		{
			cosine = constrain(cosine, -0.999f, 0.999f);
			const float sine = sqrt(1.f - cosine * cosine);
			const float armTwo = degrees(atan2(sine, cosine));
			const float armOne = normalizeAngleDeg(degrees(atan2(target.y, target.x) -
				atan2(_params->armTwoLength * sin(radians(armTwo)),
					length + _params->armTwoLength * cos(radians(armTwo)))));
			target.x = length * cos(radians(armOne)) +
				_params->armTwoLength * cos(radians(armOne + armTwo));
			target.y = length * sin(radians(armOne)) +
				_params->armTwoLength * sin(radians(armOne + armTwo));
		}
		return target;
	}

	Coordinates Kinematics::forwardKinematics(
		float armOneDegree, float armTwoDegree, float leadScrewDisplacement)
	{
		Coordinates calculated;
		auto length = (_params->armOneLength -
			((_params->leadScrewDistance + leadScrewDisplacement) * sin(20 * PI / 180)));
		calculated.x = length * cos(radians(armOneDegree)) +
			_params->armTwoLength * cos(radians(armOneDegree + armTwoDegree));
		calculated.y = length * sin(radians(armOneDegree)) +
			_params->armTwoLength * sin(radians(armOneDegree + armTwoDegree));
		calculated.z = currentZ(leadScrewDisplacement);
		return calculated;
	}

	JointParameters Kinematics::solveJoints(
		float targetX, float targetY, float targetZ, bool _armPositive)
	{
		JointParameters joints{};
		joints.displacementZ =
			((targetZ - _params->baseHeight + _params->gripperHeight) / cos(20 * PI / 180)) -
			_params->leadScrewDistance;
		const auto length = _params->armOneLength -
			(_params->leadScrewDistance + joints.displacementZ) * sin(20 * PI / 180);
		float cosine = (sq(targetX) + sq(targetY) - sq(length) - sq(_params->armTwoLength)) /
			(2.0f * length * _params->armTwoLength);
		// A stretched arm stands exactly at the edge of its reach, a rounding error must not put it outside.
		constexpr float Rounding = 1e-5f, RoundingMm = 1e-3f;
		if (fabsf(joints.displacementZ) < RoundingMm) joints.displacementZ = 0;
		if (fabsf(joints.displacementZ - _params->movableZDistance) < RoundingMm)
			joints.displacementZ = _params->movableZDistance;
		const bool outOfRange = cosine < -1.f - Rounding || cosine > 1.f + Rounding;
		cosine = constrain(cosine, -1.f, 1.f);
		const float sine = sqrt(1.f - cosine * cosine);
		const float positive = degrees(atan2(sine, cosine));
		const float negative = degrees(atan2(-sine, cosine));
    joints.thetaTwo = _armPositive ? positive : negative;
		joints.thetaOne = normalizeAngleDeg(degrees(atan2(targetY, targetX) -
			atan2(_params->armTwoLength * sin(radians(joints.thetaTwo)),
				length + _params->armTwoLength * cos(radians(joints.thetaTwo)))));
		joints.valid = !(outOfRange || !isfinite(joints.thetaOne) || !isfinite(joints.thetaTwo) ||
			joints.displacementZ > _params->movableZDistance || joints.displacementZ < 0);
		return joints;
	}

	JointParameters Kinematics::inverseKinematics(float &requiredX, float &requiredY,
		float &requiredZ, float thetaOne, float thetaTwo, float displacementZ,
		float leadScrewDisplacement,
		bool _armPositive)
	{
		auto joints = solveJoints(requiredX, requiredY, requiredZ, _armPositive);
		if (!joints.valid)
		{
			joints.thetaOne = thetaOne;
			joints.thetaTwo = thetaTwo;
			joints.displacementZ = displacementZ;
			auto previous = forwardKinematics(thetaOne, thetaTwo, displacementZ);
			requiredX = previous.x;
			requiredY = previous.y;
			requiredZ = previous.z;
			return joints;
		}
		joints.zDirection = !(requiredZ > currentZ(leadScrewDisplacement));
		return joints;
	}

	float Kinematics::currentZ(float leadScrewDisplacement)
	{
		return _params->baseHeight +
			(_params->leadScrewDistance + leadScrewDisplacement) * cos(20 * PI / 180) -
			_params->gripperHeight;
	}
} // namespace lukeRobot

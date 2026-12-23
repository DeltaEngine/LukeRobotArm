#include "parameterConfig.h"
#include <Preferences.h>
#include <cmath>
#include <cstring>

namespace lukeRobot
{
	Parameters::Parameters()
	{
		updateMotionDistances();
	}

	struct ParameterField
	{
		const char *name;
		float Parameters::*number;
		uint16_t Parameters::*integer;
		float minimum, maximum;
		bool readOnly = false;
	};

	static const ParameterField fields[] = {
		{"baseHeight", &Parameters::baseHeight, nullptr, 0, 10000},
		{"leadScrewDistance", &Parameters::leadScrewDistance, nullptr, 0.001f, 10000},
		{"armOneLength", &Parameters::armOneLength, nullptr, 0.001f, 10000},
		{"armTwoLength", &Parameters::armTwoLength, nullptr, 0.001f, 10000},
		{"gripperHeight", &Parameters::gripperHeight, nullptr, 0, 10000},
		{"cameraHeight", &Parameters::cameraHeight, nullptr, 0, 10000},
		{"movableZDistance", &Parameters::movableZDistance, nullptr, 0.001f, 10000},
		{"dcSpeedFactor", &Parameters::dcSpeedFactor, nullptr, 0, 1},
		{"limitTorqueThreshold", nullptr, &Parameters::limitTorqueThreshold, 1, 1000},
		{"targetVelocitySteps", nullptr, &Parameters::targetVelocitySteps, 1, 1700},
		{"targetAcceleration", nullptr, &Parameters::targetAcceleration, 1, 254},
		{"targetTorque", nullptr, &Parameters::targetTorque, 1, 1000},
		{"servoOneVelocity", nullptr, &Parameters::servoOneVelocity, 0, 3400, true},
		{"servoOneAcceleration", nullptr, &Parameters::servoOneAcceleration, 0, 508, true},
		{"minStepsToFullSpeed1", nullptr, &Parameters::minStepsToFullSpeed1, 0, 65535, true},
		{"minStepsToFullSpeed2", nullptr, &Parameters::minStepsToFullSpeed2, 0, 65535, true}};

	static const ParameterField *findField(const char *name)
	{
		for (const auto &field : fields)
			if (!strcmp(name, field.name)) return &field;
		return nullptr;
	}

	static bool validField(const ParameterField *field, JsonVariantConst value)
	{
		if (!field || field->readOnly || !value.is<float>()) return false;
		float number = value.as<float>();
		return std::isfinite(number) && number >= field->minimum && number <= field->maximum &&
					 (!field->integer || value.is<uint16_t>());
	}

	void Parameters::updateMotionDistances()
	{
		minStepsToFullSpeed1 = (servoOneVelocity * servoOneVelocity) / (100 * servoOneAcceleration);
		minStepsToFullSpeed2 =
			(targetVelocitySteps * targetVelocitySteps) / (100 * targetAcceleration);
	}

	void Parameters::writeJson(JsonObject object, bool writableOnly) const
	{
		for (const auto &field : fields)
		{
			if (writableOnly && field.readOnly) continue;
			if (field.number)
				object[field.name] = this->*field.number;
			else
				object[field.name] = this->*field.integer;
		}
		if (!writableOnly) object["gripper"] = static_cast<uint8_t>(gripper);
	}

	bool Parameters::applyJson(JsonObjectConst object, String &error)
	{
		if (object.isNull() || !object.size())
		{
			error = "Supply a non-empty JSON object of writable parameters";
			return false;
		}
		for (JsonPairConst value : object)
			if (!validField(findField(value.key().c_str()), value.value()))
			{
				error = String("Unknown, read-only, or out-of-range parameter: ") + value.key().c_str();
				return false;
			}
		for (JsonPairConst value : object)
		{
			const auto &field = *findField(value.key().c_str());
			if (field.number)
				this->*field.number = value.value().as<float>();
			else
				this->*field.integer = value.value().as<uint16_t>();
		}
		servoOneVelocity = 2 * targetVelocitySteps;
		servoOneAcceleration = 2 * targetAcceleration;
		updateMotionDistances();
		return true;
	}

	void Parameters::loadSavedParameters(Preferences &preferences)
	{
		if (!preferences.isKey("parameters")) return;
		JsonDocument document;
		String error;
		auto parsed = deserializeJson(document, preferences.getString("parameters", ""));
		if (parsed || !applyJson(document.as<JsonObjectConst>(), error))
			Serial.printf("Invalid stored parameters: %s\n", parsed ? parsed.c_str() : error.c_str());
	}

	bool Parameters::saveParameters() const
	{
		Preferences preferences;
		if (!preferences.begin("lukeStorage", false)) return false;
		JsonDocument document;
		writeJson(document.to<JsonObject>(), true);
		String json;
		if (document.overflowed() || serializeJson(document, json) != measureJson(document))
		{
			preferences.end();
			return false;
		}
		bool saved = preferences.putString("parameters", json) == json.length();
		preferences.end();
		return saved;
	}
} // namespace lukeRobot

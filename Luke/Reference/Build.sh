#!/bin/sh
# Compiles the kinematics and the paths of the firmware for this computer and writes Reference.csv.
# Usage: sh Build.sh, clang++ has to be on PATH.
set -e
here=$(cd "$(dirname "$0")" && pwd)
work="$here/obj"
mkdir -p "$work"
cat > "$work/Arduino.h" <<'STUB'
#pragma once
#include <cmath>
#include <cstdint>
#include <string>
using std::isfinite;
typedef uint8_t byte;
#define PI 3.1415926535897932384626433832795
#define radians(deg) ((deg) * 0.017453292519943295769236907684886)
#define degrees(rad) ((rad) * 57.295779513082320876798154814105)
#define sq(x) ((x) * (x))
#define constrain(amt, low, high) ((amt) < (low) ? (low) : ((amt) > (high) ? (high) : (amt)))
typedef std::string String;
STUB
printf '#pragma once\nstruct JsonObject {};\nstruct JsonObjectConst {};\n' > "$work/ArduinoJson.h"
robot="$here/../../Server/Robot"
# One function of the firmware by its name
take() { tr -d '\r' < "$robot/src/$1" | awk -v name="Luke::$2(" 'index($0, name) && /^\t[A-Za-z]/ { found = 1 } found { print } found && /^\t}/ { exit }'; }
{
	take Luke.cpp isJointAngleValid
	for name in validateJoints reachableHeight isReachable pathPoint validateCartesian prepareCartesianTargets; do
		take motion.cpp $name
	done
} > "$work/Validation.inc"
take motion.cpp startMotionCommand | sed -n '/const float height/,/_trajectoryDuration =/p' > "$work/Duration.inc"
clang++ -std=c++17 -O1 -ffp-contract=off -I "$work" -I "$robot/include" "$here/Reference.cpp" "$robot/src/kinematics.cpp" \
	-o "$work/Reference.exe"
"$work/Reference.exe" | tr -d '\r' > "$here/Reference.csv"
wc -l "$here/Reference.csv"

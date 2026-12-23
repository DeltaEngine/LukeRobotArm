#!/bin/sh
# Compiles the kinematics and the time curve of the firmware for this computer and writes Reference.csv.
# Usage: sh Build.sh "<folder of the firmware Luke Robot v3>", clang++ has to be on PATH.
# The line ranges belong to r161, look for the named functions when the firmware changed.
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
# Luke::isJointAngleValid, then validateJoints, validateCartesian and prepareCartesianTargets
{ sed -n 337,346p "$1/src/Luke.cpp"; sed -n '238,300p;455,479p' "$1/src/motion.cpp"; } > "$work/Validation.inc"
# the duration of a trajectory in Luke::startMotionCommand
sed -n 606,608p "$1/src/motion.cpp" > "$work/Duration.inc"
clang++ -std=c++17 -O1 -ffp-contract=off -I "$work" -I "$1/include" "$here/Reference.cpp" "$1/src/kinematics.cpp" \
	-o "$work/Reference.exe"
"$work/Reference.exe" | tr -d '\r' > "$here/Reference.csv"
wc -l "$here/Reference.csv"

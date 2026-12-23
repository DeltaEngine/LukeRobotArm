#pragma once
#include <Arduino.h>
#if DEBUG
template <typename... Arguments> inline void DebugPrint(const char *format, Arguments... arguments)
{
	Serial.printf(format, arguments...);
}
#else
#define DebugPrint(...) ((void)0)
#endif

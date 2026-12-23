#pragma once
#include <Arduino.h>

// Says the problems nobody asked about: no internet, the robot controller (GET /status on wifi.robotIP) not
// answering, its servo motors missing or not responding. Each problem is said once when it shows up and again only
// after it was gone.
class StatusMonitor
{
public:
	void begin();

private:
	static void task(void *param);
};

extern StatusMonitor statusMonitor;

#pragma once
#include <Adafruit_NeoPixel.h>
#include "Constants.h"

enum LEDMode
{
	SOLID = 0,
	BLINK = 1,
	WHITE_SWAP = 2,
	RGB_SLOW = 3,
	RGB_FAST = 4,
	RGBW_SLOW = 5,
	RGBW_FAST = 6
};

extern int targetR;
extern int targetG;
extern int targetB;
extern int step;
extern LEDMode mode;
extern Adafruit_NeoPixel pixels;

void setupLED();
void setPixels(int red, int green, int blue);
void updateLEDs();
static void advanceLEDs();
static void advanceRainbow();
LEDMode parseModeString(const String& modeStr);
#include "debug.h"
#include "LED.h"

int targetR = 255;
int targetG = 255;
int targetB = 255;
int step = 0;
LEDMode mode = LEDMode::SOLID;
Adafruit_NeoPixel pixels(NUMPIXELS, LED_PIN, NEO_GRB + NEO_KHZ800);

static unsigned long lastLedUpdate = millis();

void setupLED()
{
	pixels.begin();
	pixels.setBrightness(100);
	setPixels(255, 255, 255);
}

void setPixels(int red, int green, int blue)
{
	DebugPrint("Setting Pixels to red:%d green:%d blue:%d\n", red, green, blue);
	pixels.clear();
	pixels.fill(pixels.Color(red, green, blue), 0, NUMPIXELS);
	pixels.show();
}

static void advanceRainbow()
{
	const uint8_t colors[][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}};
	setPixels(colors[step][0], colors[step][1], colors[step][2]);
	bool includeWhite = mode == LEDMode::RGBW_SLOW || mode == LEDMode::RGBW_FAST;
	step = (step + 1) % (includeWhite ? 4 : 3);
}

static void advanceLEDs()
{
	switch (mode)
	{
	case LEDMode::BLINK:
		if (step % 2 == 0)
			setPixels(targetR, targetG, targetB);
		else
			setPixels(0, 0, 0);
		step = (step + 1) % 2;
		break;
	case LEDMode::WHITE_SWAP:
		if (step % 2 == 0)
			setPixels(255, 255, 255);
		else
			setPixels(targetR, targetG, targetB);
		step = (step + 1) % 2;
		break;
	case LEDMode::RGB_SLOW:
	case LEDMode::RGB_FAST:
	case LEDMode::RGBW_SLOW:
	case LEDMode::RGBW_FAST:
		advanceRainbow();
		break;
	default:
		setPixels(targetR, targetG, targetB);
		break;
	}
}

void updateLEDs()
{
	if (mode == LEDMode::SOLID) return;
	unsigned long now = millis();
	unsigned long interval = 500;
	if (mode == LEDMode::RGB_FAST || mode == LEDMode::RGBW_FAST)
	{
		interval = 250;
	}
	if (now - lastLedUpdate >= interval)
	{
		lastLedUpdate = now;
		advanceLEDs();
	}
}

LEDMode parseModeString(const String &modeStr)
{
	if (modeStr == "blink") return LEDMode::BLINK;
	if (modeStr == "white_swap") return LEDMode::WHITE_SWAP;
	if (modeStr == "rgb_slow") return LEDMode::RGB_SLOW;
	if (modeStr == "rgb_fast") return LEDMode::RGB_FAST;
	if (modeStr == "rgbw_slow") return LEDMode::RGBW_SLOW;
	if (modeStr == "rgbw_fast") return LEDMode::RGBW_FAST;
	return LEDMode::SOLID;
}

#pragma once
#include <Arduino.h>

// Everything Luke understands; the spoken phrases for each are in Listener.cpp
enum class VoiceCommand : int
{
	// Start and end listening, all their phrases contain "luke"
	Wake = 1,
	Goodbye,
	// Not spoken: what a wake phrase becomes while Luke is already listening
	StillListening,
	// "hi", "hello" while Luke isn't listening: he tells how to wake him up
	Greeting,
	Commands,
	HowAreYou,
	Name,
	Thanks,
	IpAddress,
	MoveUp,
	MoveDown,
	MoveLeft,
	MoveRight,
	MoveForward,
	MoveBackward,
	RotateLeft90,
	RotateLeft45,
	RotateLeft30,
	RotateRight90,
	RotateRight45,
	RotateRight30,
	Grab,
	Release,
	Stop,
	StorePosition,
	RepeatMovement,
	ClearPositions,
	StorePosition1,
	StorePosition2,
	StorePosition3,
	MoveToPosition1,
	MoveToPosition2,
	MoveToPosition3,
	RememberCup,
	RememberBall,
	RememberBox,
	RememberBin,
	MoveToCup,
	MoveToBall,
	MoveToBox,
	MoveToBin
};

// Recognizes fixed English phrases from the ES8311 mic on the P4 itself (ESP-SR AFE + MultiNet7). Luke only
// listens to commands after a wake phrase ("hi luke") until a goodbye or stop phrase ("bye luke", "stop"), before
// that MultiNet only knows the wake and greeting phrases. Nothing is heard while the web app talks to the user
// (Speaker::suppress).
// Needs the speech models in the "model" partition (flash_models.py adds them to every upload).
class Listener
{
public:
	bool begin();
	// Between a wake and a goodbye phrase
	bool isListening() const;

private:
	static void feedTask(void *param);
	static void detectTask(void *param);
	static void detectSpeech(int16_t *samples);
	// A command MultiNet heard, only wake counts while Luke isn't listening
	void handle(VoiceCommand command);
};

extern Listener listener;

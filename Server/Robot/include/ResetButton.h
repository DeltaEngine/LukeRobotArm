#pragma once

// The button on GPIO0. A short press takes back an error or a stop and frees the connection, 3 seconds restart the
// robot. Who keeps holding it for 5 to 15 seconds more and then lets go deletes all settings.
// Holding it while the power comes on does not work: the chip then waits for an upload and starts no firmware.
// Call this first in setup(), nothing moves before the button is released.
void setupResetButton();

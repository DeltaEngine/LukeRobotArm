/* One call for each recorded row and a checksum of all results, the same for the bench in QEMU and for the board. */
#pragma once
#include "LukeStrict.h"
#include <stdint.h>
#include <string.h>
/* What Bench/Test.sh prints for the Forward and Solve rows. */
#define LUKE_CHECKSUM 3144883853u
#ifndef ARM_ONE
#define ARM_ONE 277.458
#endif
static const luke_geometry arm = {{ 85.765, 122.429, ARM_ONE, 212.994, 222.55, 370, 1, 1500, 25 }};
static const char *call_row(int row, double out[3])
{
	const double *in = rows[row].in;
	if (rows[row].kind == 0) return luke_forward(&arm, in, out);
	if (rows[row].kind == 1) return luke_solve(&arm, in, in[3] != 0, out);
	return luke_plan(&arm, in, in + 3, in[6], out);
}
static uint32_t add_result(uint32_t sum, const char *error, const double out[3])
{
	uint32_t words[6] = { 1 };
	if (!error) memcpy(words, out, sizeof(words));
	for (int at = 0; at < 6; ++at) sum = (sum ^ words[at]) * 16777619u;
	return sum;
}

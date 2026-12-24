/* Runs every recorded row on a bare riscv32 machine of QEMU, prints the bits of the results, instructions and stack. */
#include "../LukeStrict.h"
#include "rows.h"
#include "../Calls.h"
#include <stdint.h>
#include <string.h>
extern char stack_low[];
static void put(char letter) { *(volatile char *)0x10000000 = letter; }
static void text(const char *words) { while (*words) put(*words++); }
static void number(uint64_t value) { char digits[21]; int at = 20; digits[20] = 0; do digits[--at] = '0' + value % 10; while (value /= 10); text(digits + at); put(' '); }
static void hexadecimal(double value) { uint64_t bits; memcpy(&bits, &value, 8); for (int at = 60; at >= 0; at -= 4) put("0123456789abcdef"[bits >> at & 15]); put(' '); }
static uint32_t instructions(void) { uint32_t now; __asm__ volatile("csrr %0, minstret" : "=r"(now)); return now; }
static __attribute__((noinline)) void paint(void) { char *here = __builtin_frame_address(0); memset(stack_low, 0xa5, here - 256 - stack_low); }
static unsigned untouched(void) { unsigned at = 0; while (stack_low[at] == (char)0xa5) ++at; return at; }
#ifndef ROUNDS
#define ROUNDS 1
#endif
void broken(uint32_t cause, uint32_t at, uint32_t value) { text("fault "); number(cause); hexadecimal(*(double *)&(uint64_t){ (uint64_t)at << 32 | value }); put('\n'); }
/* One task: a plain compare and write. ESP-IDF brings its own, like errno of newlib. */
#pragma GCC diagnostic ignored "-Wbuiltin-declaration-mismatch"
_Bool __atomic_compare_exchange_8(volatile void *place, void *expected, unsigned long long value, int won, int lost)
{
	unsigned long long *now = (void *)place, *old = expected;
	if (*now == *old) { *now = value; return 1; }
	*old = *now;
	return 0;
}
struct _reent;
struct _reent *__getreent(void) { static double state[64]; return (struct _reent *)state; }
int main(void)
{
	unsigned base, high = 0;
	double out[3];
	uint32_t sum = 0;
	uint32_t before = instructions(), nothing = instructions() - before;
	for (int round = 0; round < ROUNDS; ++round)
		for (int row = 0; row < (int)(sizeof(rows) / sizeof(*rows)); ++row) {
			paint();
			base = (char *)__builtin_frame_address(0) - stack_low;
			before = instructions();
			const char *error = call_row(row, out);
			uint32_t spent = instructions() - before - nothing;
			unsigned deep = base - untouched();
			if (deep > high) high = deep;
			if (round) continue;
			if (rows[row].kind < 2) sum = add_result(sum, error, out);
			number(row); number(rows[row].kind); number(spent); number(deep); number(luke_memory_used());
			if (error) { text("! "); text(error); } else for (int at = 0; at < 3; ++at) hexadecimal(out[at]);
			put('\n');
		}
	text("kept "); number(luke_memory_kept()); text("most "); number(luke_memory_most()); text("stack "); number(high); text("checksum "); number(sum); put('\n');
	return 0;
}

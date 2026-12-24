/* 10,000 calls of the Strict package Luke on the board: results, times, memory and stack, again every ten seconds. */
#include <Arduino.h>
#include "rows.h"
#include "../../Calls.h"
static constexpr int calls = 10000, stackBytes = 16384;
static constexpr int rowCount = sizeof(rows) / sizeof(*rows);
struct Times { uint32_t shortest = UINT32_MAX, longest = 0; uint64_t all = 0; int count = 0; };

static uint32_t cyclesOf(int row, double out[3], const char *&error)
{
	const uint32_t start = esp_cpu_get_cycle_count();
	error = call_row(row, out);
	return esp_cpu_get_cycle_count() - start;
}
static void add(Times &times, uint32_t cycles)
{
	times.shortest = min(times.shortest, cycles);
	times.longest = max(times.longest, cycles);
	times.all += cycles;
	++times.count;
}
static void print(const char *name, const Times &times)
{
	const float perMicro = getCpuFrequencyMhz();
	Serial.printf("%s: %d calls, shortest %.1f, average %.1f, longest %.1f microseconds\n", name, times.count,
		times.shortest / perMicro, times.all / perMicro / times.count, times.longest / perMicro);
}
static void show(int row, const char *error, const double out[3])
{
	Serial.printf("row %d: ", row);
	if (error) Serial.println(error);
	else Serial.printf("%.9g %.9g %.9g\n", out[0], out[1], out[2]);
}
static void measure(void *)
{
	static const char *const names[] = { "Forward", "Solve", "Move with limits" };
	double out[3];
	const char *error;
	unsigned deepest = 0;
	for (int round = 1;; ++round) {
		Times times[3];
		uint32_t sum = 0;
		const size_t before = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
		for (int row = 0, call = 0, isFirst = 1; call < calls; ++row) {
			if (row == rowCount) row = isFirst = 0;
			if (rows[row].kind == 2 && rows[row].in[6] != LUKE_MOVE) continue;
			add(times[rows[row].kind], cyclesOf(row, out, error));
			if (isFirst && rows[row].kind < 2) sum = add_result(sum, error, out);
			++call;
		}
		if (round == 1) deepest = stackBytes - uxTaskGetStackHighWaterMark(nullptr);
		const size_t after = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
		Serial.printf("\nround %d at %lu MHz\n", round, (unsigned long)getCpuFrequencyMhz());
		for (int kind = 0; kind < 3; ++kind) print(names[kind], times[kind]);
		for (int row = 0; row < 5; ++row) { error = call_row(row, out); show(row, error, out); }
		Serial.printf("results %s those of QEMU\n", sum == LUKE_CHECKSUM ? "are bit equal to" : "DIFFER from");
		Serial.printf("free memory before %u, after %u\n", (unsigned)before, (unsigned)after);
		Serial.printf("fixed block: %u kept, %u at most\n", luke_memory_kept(), luke_memory_most());
		Serial.printf("deepest stack %u bytes, printing not included\n", deepest);
		vTaskDelay(pdMS_TO_TICKS(10000));
	}
}
void setup()
{
	Serial.begin(115200);
	delay(500);
	xTaskCreatePinnedToCore(measure, "measure", stackBytes, nullptr, 5, nullptr, 1);
}
void loop() { vTaskDelay(portMAX_DELAY); }

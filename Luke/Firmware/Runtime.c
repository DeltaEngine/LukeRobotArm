/* What the package Luke needs of the Strict runtime: a fixed block instead of the collector, no traces, one task.
   The block holds the constants first, everything after them is free again with the next call. */
#include "LukeStrict.h"
#include <setjmp.h>
#include <stdint.h>
#include <string.h>
#ifndef LUKE_BLOCK
#define LUKE_BLOCK 8192
#endif
#define FAILURE 9221683186994511872ull
typedef union { double number; uint64_t bits; } slot;
typedef struct { double items, used, capacity, data, index; } holder;
typedef struct { double length, holder; } view;
static _Alignas(16) char block[LUKE_BLOCK];
static unsigned used, kept, most;
static int is_full, is_building;
static jmp_buf out_of_memory;
extern double strict_struct_destination;
double ArmPlan_Solve_4(double self, double x, double y, double z, double is_positive);
double ArmPlan_Forward_3(double self, double base, double arm, double column);
double ArmPlan_Plan_5(double self, double start, double x, double y, double z, double clearance);
_Bool strict_is_failure(double value);
double strict_error_name(double value);
double strict_error_named(const char *name);
double strict_list_new(double capacity, double length);
double strict_list_length(double list);
double *strict_list_items(double list);

static double pointer(const void *place) { return (slot){ .bits = (uintptr_t)place }.number; }
static void *place(double value) { return (void *)(uintptr_t)(slot){ value }.bits; }

void *strict_alloc(int64_t size)
{
	unsigned need = ((unsigned)size + 15) & ~15u;
	if (size < 0 || size > LUKE_BLOCK || need > LUKE_BLOCK - used) { is_full = is_building; longjmp(out_of_memory, 1); }
	void *start = block + used;
	used += need;
	if (used > most) most = used;
	return start;
}
void *strict_gc_allocate(int64_t size, int64_t kind) { return strict_alloc(size); }
void strict_pin(double value) { kept = used; }

/* Nothing is collected, so nothing has to be counted or marked. */
void strict_rc_written(void *at) {}
void strict_rc_written_in(void *at, void *owner) {}
void strict_gc_written(void *at) {}
void strict_gc_written_in(void *at, void *owner) {}
void strict_gc_written_single(void *at, double value) {}
void strict_rc_dead(double old, double value) {}
void strict_rc_put(double *at, double value) { *at = value; }
_Bool strict_rc_unshared(double value) { return 0; }
void strict_struct_destine(double value) { strict_struct_destination = 0; }

/* No traces and no accounting of test time. */
double strict_traced(double value, const void *where, int64_t line, double a, double b, double c, double d) { return value; }
double strict_traced_checked(double value, const void *where, int64_t line, double a, double b, double c, double d) { return value; }
double strict_trace(double value, const void *where, int64_t line) { return value; }
double strict_trace_checked(double value, const void *where, int64_t line) { return value; }
double strict_testbudget_entered(double self) { return 0; }
double strict_testbudget_left(double self, double entered) { return 0; }

/* One task: nobody else builds a constant at the same time. */
_Bool strict_constant_blocked(void *state, void *wait) { is_building = 1; return 1; }
_Bool strict_cache_claim(uint64_t *cache) { if (*cache) return 0; *cache = 1; is_building = 1; return 1; }

const char *strict_text_ptr(double text) { return place(text); }
double strict_text_equal(double one, double other) { return !strcmp(place(one), place(other)); }
double strict_text_concat(double left, double right)
{
	const char *first = place(left), *second = place(right);
	unsigned length = strlen(first), all = length + strlen(second);
	uint64_t *text = strict_alloc(17 + all);
	text[0] = text[1] = all;
	memcpy((char *)(text + 2) + length, second, all - length + 1);
	memcpy(text + 2, first, length);
	return pointer(text + 2);
}
/* Up to three decimals, enough for the messages. Strict itself writes the shortest text that reads back the same. */
double strict_number_text(double number)
{
	char digits[24];
	int at = 23, is_negative = number < 0;
	if (!(number > -2e6 && number < 2e6)) return pointer("far");
	unsigned whole = (unsigned)((is_negative ? -number : number) * 1000 + 0.5), decimals = 3;
	digits[at] = 0;
	while (decimals && whole % 10 == 0) { whole /= 10; --decimals; }
	for (unsigned count = decimals; count; --count) { digits[--at] = '0' + whole % 10; whole /= 10; }
	if (decimals) digits[--at] = '.';
	do digits[--at] = '0' + whole % 10; while (whole /= 10);
	if (is_negative) digits[--at] = '-';
	return strict_text_concat(pointer(digits + at), pointer(""));
}
double strict_any_error(void) { return strict_error_named(""); }
double strict_index_error(double name) { return strict_error_named("IndexOutOfRange"); }
double strict_error_report(double error) { return strict_error_name(error); }

static double copied(double capacity, const double *one, int count, const double *other, int more)
{
	double list = strict_list_new(capacity, count + more), *items = strict_list_items(list);
	memcpy(items, one, count * sizeof(double));
	memcpy(items + count, other, more * sizeof(double));
	return list;
}
double strict_list_slice(double list, double start, double count)
{
	int length = strict_list_length(list), from = start, many = count;
	if (from < 0) from = 0;
	if (many > length - from) many = length - from;
	return copied(length, strict_list_items(list) + from, many < 0 ? 0 : many, 0, 0);
}
double strict_list_concat_numbers(double one, double other)
{
	int length = strict_list_length(one), more = strict_list_length(other);
	return copied(length + more, strict_list_items(one), length, strict_list_items(other), more);
}
double strict_list_add(double list, double element)
{
	if (list == 0) list = strict_list_new(4, 0);
	int length = strict_list_length(list);
	const view *old = place(list);
	holder *owner = place(old->holder);
	if (!owner || owner->used != length || owner->capacity <= length)
		return copied(2 * length + 8, strict_list_items(list), length, &element, 1);
	((double *)place(owner->items))[length] = element;
	owner->used = length + 1;
	view *grown = strict_alloc(sizeof(view));
	grown->length = length + 1;
	grown->holder = old->holder;
	return pointer(grown);
}
double strict_list_get_packed(double list, int64_t at) { return strict_list_items(list)[at]; }
double *strict_list_restore(double list) { return strict_list_items(list); }
double fmaximum(double one, double other) { return one != one || one > other ? one : other; }

/* A list of numbers that stays where it is. */
static double fixed(const luke_geometry *geometry)
{
	static holder owner;
	static view list;
	owner = (holder){ pointer(geometry->values), 9, 0, 0, 0 };
	list = (view){ 9, pointer(&owner) };
	return pointer(&list);
}
static const char *result(double found, double numbers[3])
{
	if (strict_is_failure(found)) return place(strict_error_name(found));
	memcpy(numbers, place(found), 3 * sizeof(double));
	return 0;
}
/* When the block runs full while constants are built, they stay half built: then no later call may use them. */
#define START if (is_full || setjmp(out_of_memory)) return "OutOfMemory"; used = kept; is_building = 0; strict_struct_destination = 0
const char *luke_solve(const luke_geometry *geometry, const double target[3], int is_positive, double joints[3])
{
	START;
	return result(ArmPlan_Solve_4(fixed(geometry), target[0], target[1], target[2], is_positive ? 1 : 0), joints);
}
const char *luke_forward(const luke_geometry *geometry, const double joints[3], double position[3])
{
	START;
	return result(ArmPlan_Forward_3(fixed(geometry), joints[0], joints[1], joints[2]), position);
}
const char *luke_plan(const luke_geometry *geometry, const double start[3], const double target[3], double clearance,
	double joints[3])
{
	START;
	return result(ArmPlan_Plan_5(fixed(geometry), pointer(start), target[0], target[1], target[2], clearance), joints);
}
unsigned luke_memory_kept(void) { return kept; }
unsigned luke_memory_used(void) { return used; }
unsigned luke_memory_most(void) { return most; }

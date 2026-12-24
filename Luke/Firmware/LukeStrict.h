/* The Strict package Luke for firmware: Kinematics.Solve, Kinematics.Forward and Planner.After.
   One task at a time. Takes no memory from the system. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
/* The members of Geometry in their order: base height, lead screw distance, arm one, arm two, gripper height, column
   travel, column speed factor, servo steps per second, servo acceleration. */
typedef struct { double values[9]; } luke_geometry;
/* Joints are base, arm and column. All functions return 0 or the text of the error, which lives until the next call. */
const char *luke_solve(const luke_geometry *geometry, const double target[3], int is_positive, double joints[3]);
const char *luke_forward(const luke_geometry *geometry, const double joints[3], double position[3]);
/* The clearance of a plain move without a height to travel at. */
#define LUKE_MOVE -1000.0
const char *luke_plan(const luke_geometry *geometry, const double start[3], const double target[3], double clearance,
	double joints[3]);
/* Bytes of the fixed block (LUKE_BLOCK in Runtime.c): what the constants keep, what the last call needed with them, and
   the most that was ever in use. A call that needs more answers "OutOfMemory". */
unsigned luke_memory_kept(void);
unsigned luke_memory_used(void);
unsigned luke_memory_most(void);
#ifdef __cplusplus
}
#endif

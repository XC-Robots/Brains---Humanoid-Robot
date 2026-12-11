#pragma once
#include <stdbool.h>
#include <stdint.h>

// A request describes intent, never a servo angle or a balance correction.
typedef enum {
    MOTION_NEUTRAL,
    MOTION_NERVOUS,
    MOTION_EXCITED,
    MOTION_WAVE,
    MOTION_IDLE, MOTION_LISTEN, MOTION_CURIOUS, MOTION_THINKING,
    MOTION_NOD, MOTION_SHAKE, MOTION_SHRUG, MOTION_COUNT
} motion_kind_t;

typedef enum { ARM_RIGHT, ARM_LEFT } motion_arm_t;

typedef struct {
    motion_kind_t kind;
    int level;                 // All expressions use levels 1 through 3.
    motion_arm_t arm;          // Used only for a wave.
    int variation, tempo, gaze; // Percent 0-100, percent 50-150, degrees -10..10.
    uint32_t seed;             // 0-65535, deterministic variation across frames.
    bool styled;              // False preserves the original deterministic commands.
} motion_request_t;

extern const char *const motion_names[MOTION_COUNT];

void motion_request_submit(motion_request_t request);
void motion_request_stop(void);
void motion_request_print_status(void);

#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "motion_requests.h"

bool servo_motion_init(void);
bool servo_motion_start(motion_request_t request);
void servo_motion_stop(void);
void servo_motion_print_targets(void);
bool servo_motion_print_sample(motion_request_t request, uint32_t time_ms);

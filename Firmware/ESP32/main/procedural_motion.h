#pragma once
#include "motion_requests.h"
#define MOTION_JOINT_COUNT 20
bool procedural_valid(motion_request_t r);
float procedural_duration(motion_request_t r);
float procedural_blend(motion_request_t r);
bool procedural_loop(motion_request_t r);
void procedural_sample(motion_request_t r, float seconds, float *out);

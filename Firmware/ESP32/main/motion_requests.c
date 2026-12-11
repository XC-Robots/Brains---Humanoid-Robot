#include "motion_requests.h"
#include "commands.h"
#include "servo_motion.h"
#include "procedural_motion.h"
#include <stdbool.h>
#include <stdio.h>

// Requests start an independently scheduled dry-run target generator.
static bool has_request;
static motion_request_t last_request;
static unsigned request_count;


void motion_request_submit(motion_request_t request)
{
    // Keep validation at this boundary so future AI/Pi callers must obey it too.
    if (!procedural_valid(request)) {
        command_line("ERR invalid motion request");
        return;
    }

    if (!servo_motion_start(request)) {
        command_line("ERR motion engine unavailable");return;
    }
    last_request = request;
    has_request = true;
    ++request_count;
    command_print("OK requested motion=%s level=%d", motion_names[request.kind], request.level);
    if (request.kind == MOTION_WAVE) {
        command_print(" arm=%s", request.arm == ARM_LEFT ? "left" : "right");
    }
    if(request.styled) command_print(" seed=%lu variation=%d tempo=%d gaze=%d",(unsigned long)request.seed,request.variation,request.tempo,request.gaze);
    command_line(" mode=dry_run");
}

void motion_request_stop(void)
{
    has_request = false;
    servo_motion_stop();
    command_line("OK stopped mode=dry_run");
}

void motion_request_print_status(void)
{
    command_print("STATUS mode=dry_run servo_outputs=disabled requests=%u last_motion=%s",
           request_count, has_request ? motion_names[last_request.kind] : "none");
    if (has_request) {
        command_print(" level=%d", last_request.level);
        if (last_request.kind == MOTION_WAVE) {
            command_print(" arm=%s", last_request.arm == ARM_LEFT ? "left" : "right");
        }
    }
    command_print("\n");
}

// Timed target generation only. Deliberately no I2C/UART/PWM hardware driver.
#include "servo_motion.h"
#include "commands.h"
#include "presets_generated.h"
#include "procedural_motion.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static SemaphoreHandle_t lock;
static motion_request_t current_request;
static float angles[SERVO_COUNT], from[SERVO_COUNT];
static int64_t started_us, updated_us, blend_started_us;
static uint32_t elapsed_ms, frames;
static unsigned limited;
static bool active;

static float clamp(float x,float a,float b) { return fminf(b,fmaxf(a,x)); }
static float ease(float x) { x=clamp(x,0,1);return x*x*x*(x*(x*6-15)+10); }
static void advance(int64_t now)
{
    if (!active) return;
    float dt=(now-updated_us)/1000000.0f;
    updated_us=now;
    // A delayed task must not cause an unlimited position jump.
    dt=clamp(dt,0,.1f);
    elapsed_ms=(uint32_t)((now-started_us)/1000);
    float target[SERVO_COUNT];procedural_sample(current_request,elapsed_ms/1000.0f,target);
    float blend=ease((now-blend_started_us)/1000000.0f/procedural_blend(current_request));
    limited=0;
    for (unsigned j=0;j<SERVO_COUNT;j++) {
        const servo_config_t *c=&servo_config[j];
        float desired=from[j]+(target[j]-from[j])*blend;
        // Apply CAD limits and the calibrated output range in joint space.
        float lo=(c->low-c->center)/c->scale,hi=(c->high-c->center)/c->scale;
        float bounded=clamp(desired,fmaxf(c->min_deg,fminf(lo,hi)),fminf(c->max_deg,fmaxf(lo,hi)));
        float next=angles[j]+clamp(bounded-angles[j],-c->speed*dt,c->speed*dt);
        if (fabsf(next-desired)>.01f) limited++;
        angles[j]=next;
    }
    frames++;
    if (!procedural_loop(current_request) && elapsed_ms/1000.0f>=procedural_duration(current_request) && !limited) {
        active=false;
        if(current_request.styled && current_request.variation>0 && current_request.kind!=MOTION_NEUTRAL){
            memcpy(from,angles,sizeof(from));current_request.kind=MOTION_IDLE;
            started_us=updated_us=blend_started_us=now;elapsed_ms=0;active=true;
        }
    }
}
static void motion_task(void *unused)
{
    (void)unused;TickType_t tick=xTaskGetTickCount();
    while (true) {
        vTaskDelayUntil(&tick,pdMS_TO_TICKS(50)); // 20 Hz: 37-byte leg packet needs ~39 ms at 9600 baud.
        xSemaphoreTake(lock,portMAX_DELAY);advance(esp_timer_get_time());xSemaphoreGive(lock);
    }
}
bool servo_motion_init(void)
{
    lock=xSemaphoreCreateMutex();if (!lock) return false;
    if (xTaskCreate(motion_task,"servo_targets",4096,NULL,4,NULL)!=pdPASS) {
        vSemaphoreDelete(lock);lock=NULL;return false;
    }
    return true;
}
bool servo_motion_start(motion_request_t request)
{
    if (!lock || !procedural_valid(request)) return false;
    xSemaphoreTake(lock,portMAX_DELAY);
    // Blend from the last generated pose; never jump to the new clip's start.
    memcpy(from,angles,sizeof(from));
    bool continuing=active && procedural_loop(request) && current_request.kind==request.kind && current_request.seed==request.seed && current_request.tempo==request.tempo;
    current_request=request;updated_us=blend_started_us=esp_timer_get_time();
    if(!continuing){started_us=updated_us;elapsed_ms=0;}
    limited=0;active=true;
    xSemaphoreGive(lock);return true;
}
void servo_motion_stop(void)
{
    if (!lock) return;
    xSemaphoreTake(lock,portMAX_DELAY);active=false;xSemaphoreGive(lock);
}
static void print_joints(const float *pose)
{
    for (unsigned j=0;j<SERVO_COUNT;j++) {
        const servo_config_t *c=&servo_config[j];
        float degrees=clamp(pose[j],c->min_deg,c->max_deg);
        int target=(int)lroundf(clamp(c->center+c->scale*degrees,c->low,c->high));
        command_print("SERVO joint=%s type=%s address=%u deg=%.2f target=%d unit=%s calibrated=%u",
            c->name,c->bus?"lx224":"pca9685",c->address,degrees,target,c->bus?"position":"us",c->calibrated);
        if (!c->bus) command_print(" ticks50=%ld",lroundf(target*4096.0f/20000.0f));
        command_print("\n");
    }
}
void servo_motion_print_targets(void)
{
    float pose[SERVO_COUNT];bool running;uint32_t time,count;unsigned caps;motion_request_t r;
    xSemaphoreTake(lock,portMAX_DELAY);
    memcpy(pose,angles,sizeof(pose));running=active;time=elapsed_ms;count=frames;caps=limited;r=current_request;
    xSemaphoreGive(lock);
    command_print("TARGETS active=%u elapsed_ms=%lu frames=%lu limited=%u rate_hz=20 outputs=disabled virtual_root=omitted motion=%s seed=%lu\n",
        running,(unsigned long)time,(unsigned long)count,caps,motion_names[r.kind],(unsigned long)r.seed);
    print_joints(pose);command_line("END targets");
}
bool servo_motion_print_sample(motion_request_t request,uint32_t time_ms)
{
    if (!procedural_valid(request)) return false;
    float pose[SERVO_COUNT];procedural_sample(request,time_ms/1000.0f,pose);
    command_print("SAMPLE time_ms=%lu outputs=disabled blend=excluded slew=excluded virtual_root=omitted\n",(unsigned long)time_ms);
    print_joints(pose);command_line("END sample");return true;
}

#include "commands.h"
#include "motion_requests.h"
#include "servo_motion.h"
#include "driver/uart.h"
#include <stdarg.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

enum { PI_TX_GPIO = 21, PI_RX_GPIO = 20, PI_BAUD = 115200 };

typedef struct {
    char line[96];
    size_t length;
    bool rejected;
} command_input_t;

static bool reply_to_pi;
static bool pi_ready;
static unsigned pi_lines;

static bool start_pi_uart(void)
{
    const uart_config_t config = {
        .baud_rate = PI_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    if (uart_param_config(UART_NUM_1, &config) != ESP_OK) return false;
    if (uart_set_pin(UART_NUM_1, PI_TX_GPIO, PI_RX_GPIO,
                     UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK) return false;
    return uart_driver_install(UART_NUM_1, 2048, 2048, 0, NULL, 0) == ESP_OK;
}

void command_print(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    if (reply_to_pi) {
        char buffer[256];
        int length = vsnprintf(buffer, sizeof(buffer), format, args);
        if (length > 0 && length < sizeof(buffer)) {
            uart_write_bytes(UART_NUM_1, buffer, length);
        } else if (length < 0 || length >= sizeof(buffer)) {
            const char error[] = "ERR response formatting failed\n";
            uart_write_bytes(UART_NUM_1, error, sizeof(error) - 1);
        }
    } else {
        vprintf(format, args);
    }
    va_end(args);
}

void command_line(const char *message)
{
    command_print("%s\n", message);
}

static void print_help(void)
{
    command_line("Commands (lowercase; press Enter):");
    command_line("  hello | help | status | link | stop");
    command_line("  neutral [1-3] | nervous [1-3] | excited [1-3]");
    command_line("  wave [1-3] [left|right]");
    command_line("  idle | listen | curious | thinking | nod | shake | shrug [1-3]");
    command_line("  Optional: seed=0..65535 v=0..100 speed=50..150 gaze=-10..10");
    command_line("  targets | sample <motion> <1-3> <0-60000 ms> [left|right] [options]");
    command_line("Default level is 1; default wave arm is right.");
    command_line("DRY RUN: timed servo targets only; no servos are driven. Calibration is provisional.");
}

static bool options(char **words,size_t start,size_t count,motion_request_t *r)
{
    unsigned seen=0;
    r->tempo=100;r->variation=0;r->gaze=0;r->seed=0;
    for(size_t i=start;i<count;i++){
        const char *value=strchr(words[i],'=');int bit=0,lo=0,hi=0;
        if(!value) { command_line("ERR too many arguments");return false; }
        if(!strncmp(words[i],"seed=",5)){bit=1;hi=65535;}
        else if(!strncmp(words[i],"v=",2)){bit=2;hi=100;}
        else if(!strncmp(words[i],"speed=",6)){bit=4;lo=50;hi=150;}
        else if(!strncmp(words[i],"gaze=",5)){bit=8;lo=-10;hi=10;}
        else { command_line("ERR unknown motion option");return false; }
        value++;const char *digits=(*value=='-'&&lo<0)?value+1:value;
        if(!*digits || strlen(digits)>5 || strspn(digits,"0123456789")!=strlen(digits) || (seen&bit)) { command_line("ERR invalid or duplicate motion option");return false; }
        long n=strtol(value,NULL,10);
        if(n<lo||n>hi){command_line("ERR motion option out of range");return false;}
        if(bit==1)r->seed=n;
        if(bit==2)r->variation=n;
        if(bit==4)r->tempo=n;
        if(bit==8)r->gaze=n;
        seen|=bit;
    }
    r->styled=seen!=0;return true;
}

static bool kind_from_name(const char *name,motion_kind_t *kind)
{
    for(int i=0;i<MOTION_COUNT;i++)if(!strcmp(name,motion_names[i])){*kind=i;return true;}
    return false;
}

static void handle_command(char *line)
{
    // Tokenize in place: spaces/tabs separate words. Reject extra arguments.
    char *words[10];
    size_t count = 0;
    char *context = NULL;
    for (char *word = strtok_r(line, " \t", &context); word;
         word = strtok_r(NULL, " \t", &context)) {
        if (count == 10) {
            command_line("ERR too many arguments");
            return;
        }
        words[count++] = word;
    }
    if (count == 0) {
        return;
    }
    if (strcmp(words[0], "link") == 0) {
        if (count != 1) command_line("ERR this command takes no arguments");
        else command_print("LINK via=%s uart1=%s tx=%d rx=%d baud=%d pi_lines=%u\n",
                           reply_to_pi ? "pi" : "usb", pi_ready ? "ready" : "failed",
                           PI_TX_GPIO, PI_RX_GPIO, PI_BAUD, pi_lines);
        return;
    }
    if (strcmp(words[0],"targets")==0) {
        if(count!=1) command_line("ERR this command takes no arguments");
        else servo_motion_print_targets();
        return;
    }
    if (strcmp(words[0],"sample")==0) {
        motion_request_t r={.level=1,.arm=ARM_RIGHT};
        if(count<4) { command_line("ERR sample syntax");return; }
        if(!kind_from_name(words[1],&r.kind)){command_line("ERR sample motion");return;}
        if(strlen(words[2])!=1 || words[2][0]<'1' || words[2][0]>'3') { command_line("ERR level must be 1, 2, or 3");return; }
        r.level=words[2][0]-'0';
        if(strlen(words[3])>5 || strspn(words[3],"0123456789")!=strlen(words[3])) { command_line("ERR sample time must be 0-60000 ms");return; }
        unsigned long ms=strtoul(words[3],NULL,10);
        if(ms>60000) { command_line("ERR sample time must be 0-60000 ms");return; }
        size_t option_start=4;
        if(count>4 && !strchr(words[4],'=')) {
            if(r.kind!=MOTION_WAVE || (strcmp(words[4],"left") && strcmp(words[4],"right"))) { command_line("ERR sample arm");return; }
            r.arm=!strcmp(words[4],"left")?ARM_LEFT:ARM_RIGHT;
            option_start=5;
        }
        if(!options(words,option_start,count,&r))return;
        if(!servo_motion_print_sample(r,ms)) command_line("ERR sample unavailable");
        return;
    }

    if (strcmp(words[0], "hello") == 0 || strcmp(words[0], "help") == 0 ||
        strcmp(words[0], "status") == 0 || strcmp(words[0], "stop") == 0) {
        if (count != 1) {
            command_line("ERR this command takes no arguments");
        } else if (strcmp(words[0], "hello") == 0) {
            command_line("Hello, human!");
        } else if (strcmp(words[0], "help") == 0) {
            print_help();
        } else if (strcmp(words[0], "status") == 0) {
            motion_request_print_status();
        } else {
            motion_request_stop();
        }
        return;
    }

    motion_request_t request = {.level = 1, .arm = ARM_RIGHT};
    if (!kind_from_name(words[0],&request.kind)) {
        command_line("ERR unknown command; type help");
        return;
    }

    size_t option_start=1;
    if (count >= 2 && !strchr(words[1],'=')) {
        // Exact one-digit levels: reject 2foo, -1, 1.5, etc.
        if (strlen(words[1]) != 1 || words[1][0] < '1' || words[1][0] > '3') {
            command_line("ERR level must be 1, 2, or 3");
            return;
        }
        request.level = words[1][0] - '0';
        option_start=2;
    }
    if (option_start==2 && count>=3 && !strchr(words[2],'=')) {
        if(request.kind!=MOTION_WAVE){command_line("ERR too many arguments");return;}
        if (strcmp(words[2], "left") == 0) {
            request.arm = ARM_LEFT;
        } else if (strcmp(words[2], "right") != 0) {
            command_line("ERR arm must be left or right");
            return;
        }
        option_start=3;
    }
    if(!options(words,option_start,count,&request))return;
    motion_request_submit(request);
}

static void accept_byte(command_input_t *input, int character, bool from_pi)
{
    if (character == '\r' || character == '\n') {
        reply_to_pi = from_pi;
        if (input->rejected) {
            command_line("ERR line too long or contains unsupported characters");
        } else if (input->length > 0) {
            if (from_pi) ++pi_lines;
            input->line[input->length] = '\0';
            handle_command(input->line);
        }
        reply_to_pi = false;
        input->length = 0;
        input->rejected = false;
    } else if (input->rejected) {
        return;
    } else if (character == '\b' || character == 127) {
        if (input->length > 0) --input->length;
    } else if (character != '\t' && (character < 32 || character > 126)) {
        input->rejected = true;
    } else if (input->length < sizeof(input->line) - 1) {
        input->line[input->length++] = (char)character;
    } else {
        input->rejected = true;
    }
}

void commands_run(void)
{
    command_input_t usb_input = {0}, pi_input = {0};
    uint8_t incoming[128];
    pi_ready = start_pi_uart();
    if (!pi_ready) command_line("ERR Pi UART1 initialization failed; USB still available");
    command_line("Brains command console ready. Type help and press Enter.");
    while (true) {
        unsigned usb_count = 0;
        for (; usb_count < sizeof(incoming); ++usb_count) {
            int character = getchar();
            if (character == EOF) {
                clearerr(stdin);
                break;
            }
            accept_byte(&usb_input, character, false);
        }
        int received = pi_ready ? uart_read_bytes(UART_NUM_1, incoming, sizeof(incoming), 0) : 0;
        for (int index = 0; index < received; ++index) {
            accept_byte(&pi_input, incoming[index], true);
        }
        if (!usb_count && received <= 0) vTaskDelay(1);
    }
}

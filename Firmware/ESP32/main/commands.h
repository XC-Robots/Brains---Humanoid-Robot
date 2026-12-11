#pragma once

void commands_run(void);
void command_print(const char *format, ...) __attribute__((format(printf, 1, 2)));
void command_line(const char *message);

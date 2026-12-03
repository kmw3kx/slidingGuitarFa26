#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

void app_main(void)
{
    char command[32];
    size_t length = 0;
    bool too_long = false;

    // Process console input and output without extra buffering.
    setvbuf(stdin, NULL, _IONBF, 0);
    setvbuf(stdout, NULL, _IONBF, 0);

    printf("\nReady. Type PING and press Enter.\n");

    while (1) {
        // Try to read one character from the computer.
        int ch = getchar();

        if (ch == EOF) {
            // No character available: pause briefly, then try again.
            clearerr(stdin);
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        // Enter marks the end of a command.
        if (ch == '\r' || ch == '\n') {
            if (too_long) {
                printf("ERROR: Command too long.\n");
            } else if (length > 0) {
                // Mark the end of the text for C string functions.
                command[length] = '\0';

                if (strcmp(command, "PING") == 0) {
                    printf("PONG\n");
                } else {
                    printf("Unknown command: %s\n", command);
                }
            }

            // Prepare to receive the next command.
            length = 0;
            too_long = false;
        } else if (!too_long) {
            if (length < sizeof(command) - 1) {
                command[length] = (char)ch;
                length++;
            } else {
                // Discard the rest of an oversized command.
                too_long = true;
            }
        }
    }
}
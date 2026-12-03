#include "arms.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/**
 * Flush remaining characters on stdin until newline or EOF.
 */
static void flush_stdin(void) {
    int ch;
    while ((ch = getchar()) != '\n' && ch != EOF) {
    }
}

void read_line(const char *prompt, char *buf, size_t size) {
    if (prompt) {
        printf("%s", prompt);
        fflush(stdout);
    }
    if (!fgets(buf, (int)size, stdin)) {
        buf[0] = '\0';
        return;
    }

    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n') {
        buf[len - 1] = '\0';
    } else {
        flush_stdin();
    }

    /* Trim leading and trailing whitespace */
    size_t start = 0;
    while (buf[start] != '\0' && isspace((unsigned char)buf[start])) {
        start++;
    }
    if (start > 0) {
        memmove(buf, buf + start, strlen(buf + start) + 1);
    }
    len = strlen(buf);
    while (len > 0 && isspace((unsigned char)buf[len - 1])) {
        buf[--len] = '\0';
    }
}

void read_nonempty(const char *prompt, char *buf, size_t size) {
    while (1) {
        read_line(prompt, buf, size);
        if (buf[0] != '\0') {
            return;
        }
        printf("  [!] Input cannot be empty. Please try again.\n");
    }
}

void normalize_id(char *id) {
    for (size_t i = 0; id[i] != '\0'; i++) {
        id[i] = (char)toupper((unsigned char)id[i]);
    }
}

int read_int_range(const char *prompt, int min, int max) {
    char buf[64];
    while (1) {
        read_line(prompt, buf, sizeof(buf));
        if (buf[0] == '\0') {
            printf("  [!] Enter an integer between %d and %d.\n", min, max);
            continue;
        }
        char *end = NULL;
        long val = strtol(buf, &end, 10);
        if (*end == '\0' && val >= min && val <= max) {
            return (int)val;
        }
        printf("  [!] Invalid input. Enter an integer between %d and %d.\n", min, max);
    }
}

float read_float_range(const char *prompt, float min, float max) {
    char buf[64];
    while (1) {
        read_line(prompt, buf, sizeof(buf));
        if (buf[0] == '\0') {
            printf("  [!] Enter a number between %.2f and %.2f.\n", min, max);
            continue;
        }
        char *end = NULL;
        float val = strtof(buf, &end);
        if (*end == '\0' && val >= min && val <= max) {
            return val;
        }
        printf("  [!] Invalid input. Enter a number between %.2f and %.2f.\n", min, max);
    }
}

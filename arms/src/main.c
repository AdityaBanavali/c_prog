#include "arms.h"

#include <stdio.h>
#include <stdlib.h>

int arms_init(ARMS *app) {
    app->records = malloc(INITIAL_CAPACITY * sizeof(Student));
    if (!app->records) {
        return -1;
    }
    app->count = 0;
    app->capacity = INITIAL_CAPACITY;
    ht_init(&app->index_map);
    return 0;
}

void arms_free(ARMS *app) {
    ht_clear(&app->index_map);
    free(app->records);
    app->records = NULL;
    app->count = 0;
    app->capacity = 0;
}

static void print_menu(void) {
    printf("\n==================================================\n");
    printf("   Academic Record Management System (ARMS)\n");
    printf("==================================================\n");
    printf("  1. Register New Student\n");
    printf("  2. Update Student Record (Attendance/Course/Marks)\n");
    printf("  3. Search Student by ID\n");
    printf("  4. Display All Student Records\n");
    printf("  5. Generate Report & Export Mark Sheet (.txt)\n");
    printf("  6. Save & Exit\n");
    printf("==================================================\n");
}

int main(void) {
    ARMS app;
    if (arms_init(&app) != 0) {
        fprintf(stderr, "Fatal: Failed to initialize ARMS memory.\n");
        return EXIT_FAILURE;
    }

    int load_status = load_records(&app, DATA_FILE);
    if (load_status == 0) {
        printf("[i] Loaded %zu record(s) from '%s'.\n", app.count, DATA_FILE);
    } else if (load_status == 1) {
        printf("[i] No existing data file ('%s'). Starting fresh.\n", DATA_FILE);
    } else {
        fprintf(stderr, "[!] Warning: Could not read '%s' (corrupted or unreadable).\n", DATA_FILE);
    }

    int running = 1;
    while (running) {
        print_menu();
        int choice = read_int_range("  Select an option (1-6): ", 1, 6);

        switch (choice) {
            case 1:
                register_student(&app);
                break;
            case 2:
                update_student(&app);
                break;
            case 3:
                search_student(&app);
                break;
            case 4:
                display_all_students(&app);
                break;
            case 5:
                generate_report(&app);
                break;
            case 6:
                if (save_records(&app, DATA_FILE) == 0) {
                    printf("\n[OK] Saved %zu record(s) to '%s'. Goodbye!\n", app.count, DATA_FILE);
                } else {
                    fprintf(stderr, "\n[!] Error: Failed to save records to '%s'.\n", DATA_FILE);
                }
                running = 0;
                break;
        }
    }

    arms_free(&app);
    return EXIT_SUCCESS;
}

#include "arms.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    size_t highest_idx;
    size_t lowest_idx;
    double average;
    size_t pass_count;
    size_t fail_count;
} PerformanceSummary;

void compute_grade(float marks, char *grade_out, size_t out_size) {
    const char *grade;
    if (marks >= 90.0f) {
        grade = "A+";
    } else if (marks >= 80.0f) {
        grade = "A";
    } else if (marks >= 70.0f) {
        grade = "B+";
    } else if (marks >= 60.0f) {
        grade = "B";
    } else if (marks >= 50.0f) {
        grade = "C";
    } else if (marks >= 40.0f) {
        grade = "D";
    } else {
        grade = "F";
    }
    snprintf(grade_out, out_size, "%s", grade);
}

static int ensure_capacity(ARMS *app) {
    if (app->count < app->capacity) {
        return 0;
    }
    size_t new_cap = (app->capacity == 0) ? INITIAL_CAPACITY : app->capacity * 2;
    Student *resized = realloc(app->records, new_cap * sizeof(Student));
    if (!resized) {
        return -1;
    }
    app->records = resized;
    app->capacity = new_cap;
    return 0;
}

static void print_student_detail(const Student *s) {
    printf("\n  +--------------------------------------------------+\n");
    printf("  | Student ID   : %-33s |\n", s->id);
    printf("  | Name         : %-33s |\n", s->name);
    printf("  | Department   : %-33s |\n", s->department);
    printf("  | Course       : %-33s |\n", s->course);
    printf("  | Attendance   : %6.2f%%                           |\n", s->attendance);
    printf("  | Marks        : %6.2f / 100.00                   |\n", s->marks);
    printf("  | Grade        : %-33s |\n", s->grade);
    printf("  +--------------------------------------------------+\n");
}

static PerformanceSummary calculate_summary(const Student *records, size_t count) {
    PerformanceSummary summary = {0, 0, 0.0, 0, 0};
    double total = 0.0;

    for (size_t i = 0; i < count; i++) {
        if (records[i].marks > records[summary.highest_idx].marks) {
            summary.highest_idx = i;
        }
        if (records[i].marks < records[summary.lowest_idx].marks) {
            summary.lowest_idx = i;
        }
        total += records[i].marks;
        if (records[i].marks >= PASS_MARKS) {
            summary.pass_count++;
        } else {
            summary.fail_count++;
        }
    }
    summary.average = total / (double)count;
    return summary;
}

static void print_table_to_stream(FILE *out, const Student *records, size_t count) {
    fprintf(out, "+----+--------------+----------------------+----------------------+----------------------+---------+--------+-------+\n");
    fprintf(out, "| %-2s | %-12s | %-20s | %-20s | %-20s | %-7s | %-6s | %-5s |\n",
            "#", "Student ID", "Name", "Department", "Course", "Attend.", "Marks", "Grade");
    fprintf(out, "+----+--------------+----------------------+----------------------+----------------------+---------+--------+-------+\n");

    for (size_t i = 0; i < count; i++) {
        const Student *s = &records[i];
        fprintf(out, "| %2zu | %-12.12s | %-20.20s | %-20.20s | %-20.20s | %6.2f%% | %6.2f | %-5s |\n",
                i + 1, s->id, s->name, s->department, s->course, s->attendance, s->marks, s->grade);
    }

    fprintf(out, "+----+--------------+----------------------+----------------------+----------------------+---------+--------+-------+\n");
}

static void print_summary_to_stream(FILE *out, const Student *records, size_t count) {
    PerformanceSummary sum = calculate_summary(records, count);
    const Student *top = &records[sum.highest_idx];
    const Student *low = &records[sum.lowest_idx];

    fprintf(out, "\n--- Performance Summary ---\n");
    fprintf(out, "Total Students : %zu\n", count);
    fprintf(out, "Highest Marks  : %.2f (%s - %s)\n", top->marks, top->id, top->name);
    fprintf(out, "Lowest Marks   : %.2f (%s - %s)\n", low->marks, low->id, low->name);
    fprintf(out, "Class Average  : %.2f\n", sum.average);
    fprintf(out, "Passed (>=%.0f)  : %zu\n", PASS_MARKS, sum.pass_count);
    fprintf(out, "Failed (<%.0f)   : %zu\n", PASS_MARKS, sum.fail_count);
}

void register_student(ARMS *app) {
    Student s;
    memset(&s, 0, sizeof(s));

    printf("\n=== Register New Student ===\n");
    read_nonempty("  Student ID (e.g., 1BG24ME029): ", s.id, sizeof(s.id));
    normalize_id(s.id);

    /* O(1) duplicate check via hash table */
    if (ht_find(&app->index_map, s.id, NULL)) {
        printf("  [!] Registration failed: Student ID '%s' already exists.\n", s.id);
        return;
    }

    read_nonempty("  Full Name                    : ", s.name, sizeof(s.name));
    read_nonempty("  Department                   : ", s.department, sizeof(s.department));
    read_nonempty("  Course                       : ", s.course, sizeof(s.course));
    s.attendance = read_float_range("  Attendance % (0 - 100)       : ", 0.0f, 100.0f);
    s.marks = read_float_range("  Examination Marks (0 - 100)  : ", 0.0f, 100.0f);
    compute_grade(s.marks, s.grade, sizeof(s.grade));

    if (ensure_capacity(app) != 0) {
        printf("  [!] Memory allocation error while adding student.\n");
        return;
    }

    size_t idx = app->count;
    app->records[idx] = s;
    if (ht_insert(&app->index_map, s.id, idx) != 0) {
        printf("  [!] Failed to index student record in hash table.\n");
        return;
    }
    app->count++;

    printf("\n  [OK] Student '%s' registered with Grade '%s'.\n", s.id, s.grade);
}

void update_student(ARMS *app) {
    if (app->count == 0) {
        printf("\n  [!] No records available to update.\n");
        return;
    }

    char id[MAX_ID_LEN];
    printf("\n=== Update Student Record ===\n");
    read_nonempty("  Enter Student ID: ", id, sizeof(id));
    normalize_id(id);

    size_t idx = 0;
    if (!ht_find(&app->index_map, id, &idx)) {
        printf("  [!] Student ID '%s' not found.\n", id);
        return;
    }

    Student *s = &app->records[idx];
    print_student_detail(s);

    printf("\n  Select field to update:\n");
    printf("    1. Attendance Percentage\n");
    printf("    2. Course\n");
    printf("    3. Examination Marks (auto-updates Grade)\n");
    printf("    4. All (Attendance, Course, Marks)\n");
    printf("    0. Cancel\n");

    int choice = read_int_range("  Choice: ", 0, 4);
    switch (choice) {
        case 1:
            s->attendance = read_float_range("  New Attendance % (0 - 100): ", 0.0f, 100.0f);
            break;
        case 2:
            read_nonempty("  New Course: ", s->course, sizeof(s->course));
            break;
        case 3:
            s->marks = read_float_range("  New Marks (0 - 100): ", 0.0f, 100.0f);
            compute_grade(s->marks, s->grade, sizeof(s->grade));
            break;
        case 4:
            s->attendance = read_float_range("  New Attendance % (0 - 100): ", 0.0f, 100.0f);
            read_nonempty("  New Course: ", s->course, sizeof(s->course));
            s->marks = read_float_range("  New Marks (0 - 100): ", 0.0f, 100.0f);
            compute_grade(s->marks, s->grade, sizeof(s->grade));
            break;
        case 0:
            printf("  [i] Update cancelled.\n");
            return;
    }

    printf("\n  [OK] Record updated successfully.\n");
    print_student_detail(s);
}

void search_student(const ARMS *app) {
    if (app->count == 0) {
        printf("\n  [!] No records in the system.\n");
        return;
    }

    char id[MAX_ID_LEN];
    printf("\n=== Search Student Record ===\n");
    read_nonempty("  Enter Student ID: ", id, sizeof(id));
    normalize_id(id);

    size_t idx = 0;
    if (!ht_find(&app->index_map, id, &idx)) {
        printf("  [!] Student ID '%s' not found.\n", id);
        return;
    }

    print_student_detail(&app->records[idx]);
}

void display_all_students(const ARMS *app) {
    printf("\n=== All Student Records (%zu) ===\n", app->count);
    if (app->count == 0) {
        printf("  [i] No student records found.\n");
        return;
    }
    print_table_to_stream(stdout, app->records, app->count);
}

void generate_report(const ARMS *app) {
    printf("\n=== Academic Performance Report ===\n");
    if (app->count == 0) {
        printf("  [!] Cannot generate report: no student records found.\n");
        return;
    }

    print_summary_to_stream(stdout, app->records, app->count);

    char filename[128];
    printf("\n  Export formatted mark sheet to .txt file?\n");
    read_line("  Filename (Enter for '" DEFAULT_REPORT "', or 'n' to skip): ",
              filename, sizeof(filename));

    if (strcmp(filename, "n") == 0 || strcmp(filename, "N") == 0) {
        return;
    }
    if (filename[0] == '\0') {
        snprintf(filename, sizeof(filename), "%s", DEFAULT_REPORT);
    }

    if (export_marksheet(app, filename) == 0) {
        printf("  [OK] Mark sheet exported to '%s'.\n", filename);
    } else {
        printf("  [!] Failed to write mark sheet to '%s'.\n", filename);
    }
}

int export_marksheet(const ARMS *app, const char *filename) {
    FILE *fp = fopen(filename, "w");
    if (!fp) {
        return -1;
    }

    fprintf(fp, "=================================================================================================================\n");
    fprintf(fp, "                               ACADEMIC RECORD MANAGEMENT SYSTEM (ARMS) - MARK SHEET\n");
    fprintf(fp, "=================================================================================================================\n\n");

    print_table_to_stream(fp, app->records, app->count);
    print_summary_to_stream(fp, app->records, app->count);

    fprintf(fp, "\n=================================================================================================================\n");
    fclose(fp);
    return 0;
}

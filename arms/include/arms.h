#ifndef ARMS_H
#define ARMS_H

#include <stddef.h>

#define MAX_ID_LEN       20
#define MAX_NAME_LEN     64
#define MAX_DEPT_LEN     48
#define MAX_COURSE_LEN   48
#define MAX_GRADE_LEN    4

#define INITIAL_CAPACITY 64
#define HASH_TABLE_SIZE  257
#define PASS_MARKS       40.0f

#define DATA_FILE        "records.dat"
#define DEFAULT_REPORT   "marksheet.txt"

/**
 * Core student academic record stored in a contiguous array of structs.
 */
typedef struct {
    char id[MAX_ID_LEN];
    char name[MAX_NAME_LEN];
    char department[MAX_DEPT_LEN];
    char course[MAX_COURSE_LEN];
    float attendance;
    float marks;
    char grade[MAX_GRADE_LEN];
} Student;

/**
 * Chained hash table node mapping Student ID -> index in Student array.
 */
typedef struct HashNode {
    char key[MAX_ID_LEN];
    size_t index;
    struct HashNode *next;
} HashNode;

/**
 * Dictionary-style hash table for O(1) average lookup by Student ID.
 */
typedef struct {
    HashNode *buckets[HASH_TABLE_SIZE];
    size_t count;
} HashTable;

/**
 * Application state holding the array of structs and its lookup index.
 */
typedef struct {
    Student *records;
    size_t count;
    size_t capacity;
    HashTable index_map;
} ARMS;

/* Initialization and cleanup */
int arms_init(ARMS *app);
void arms_free(ARMS *app);

/* Hash table operations (src/hash_table.c) */
void ht_init(HashTable *ht);
void ht_clear(HashTable *ht);
int ht_insert(HashTable *ht, const char *id, size_t index);
int ht_find(const HashTable *ht, const char *id, size_t *out_index);
int ht_rebuild(HashTable *ht, const Student *records, size_t count);

/* Core record operations (src/records.c) */
void compute_grade(float marks, char *grade_out, size_t out_size);
void register_student(ARMS *app);
void update_student(ARMS *app);
void search_student(const ARMS *app);
void display_all_students(const ARMS *app);
void generate_report(const ARMS *app);

/* File persistence & export (src/storage.c) */
int load_records(ARMS *app, const char *filename);
int save_records(const ARMS *app, const char *filename);
int export_marksheet(const ARMS *app, const char *filename);

/* Input & formatting utilities (src/utils.c) */
void read_line(const char *prompt, char *buf, size_t size);
void read_nonempty(const char *prompt, char *buf, size_t size);
void normalize_id(char *id);
int read_int_range(const char *prompt, int min, int max);
float read_float_range(const char *prompt, float min, float max);

#endif /* ARMS_H */

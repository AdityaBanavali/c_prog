#include "movie_engine.h"

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct JsonBuffer {
    char *data;
    size_t len;
    size_t cap;
} JsonBuffer;

static bool ci_streq(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return false;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static bool ci_contains(const char *haystack, const char *needle) {
    if (*needle == '\0') {
        return true;
    }
    for (const char *h = haystack; *h != '\0'; h++) {
        const char *p = h;
        const char *q = needle;
        while (*p != '\0' && *q != '\0' &&
               tolower((unsigned char)*p) == tolower((unsigned char)*q)) {
            p++;
            q++;
        }
        if (*q == '\0') {
            return true;
        }
    }
    return false;
}

static MovieStatus movie_persist_if_enabled(const MovieList *list) {
    if (list == NULL || list->storage_path[0] == '\0') {
        return MOVIE_OK;
    }
    return movie_list_save(list, list->storage_path);
}

static MovieStatus movie_apply_rating(MovieList *list, Movie *movie, float rating) {
    if (movie == NULL) {
        return MOVIE_ERR_NOT_FOUND;
    }
    /* Negated range check also rejects NaN. */
    if (!(rating >= MOVIE_RATING_MIN && rating <= MOVIE_RATING_MAX)) {
        return MOVIE_ERR_INVALID_ARG;
    }
    movie->total_rating += rating;
    movie->rating_count += 1;
    movie->average_rating = movie->total_rating / (float)movie->rating_count;
    return movie_persist_if_enabled(list);
}

static int movie_compare_desc(const Movie *a, const Movie *b) {
    if (a->average_rating > b->average_rating) {
        return -1;
    }
    if (a->average_rating < b->average_rating) {
        return 1;
    }
    if (a->rating_count > b->rating_count) {
        return -1;
    }
    if (a->rating_count < b->rating_count) {
        return 1;
    }
    if (a->id < b->id) {
        return -1;
    }
    if (a->id > b->id) {
        return 1;
    }
    return 0;
}

static int qsort_movie_ptr_desc(const void *a, const void *b) {
    const Movie *ma = *(const Movie *const *)a;
    const Movie *mb = *(const Movie *const *)b;
    return movie_compare_desc(ma, mb);
}

static MovieNode *split_list(MovieNode *head) {
    MovieNode *slow = head;
    MovieNode *fast = head->next;
    while (fast != NULL && fast->next != NULL) {
        slow = slow->next;
        fast = fast->next->next;
    }
    MovieNode *mid = slow->next;
    slow->next = NULL;
    return mid;
}

static MovieNode *merge_sorted_lists(MovieNode *a, MovieNode *b) {
    MovieNode dummy;
    MovieNode *tail = &dummy;
    dummy.next = NULL;

    while (a != NULL && b != NULL) {
        if (movie_compare_desc(&a->movie, &b->movie) <= 0) {
            tail->next = a;
            a = a->next;
        } else {
            tail->next = b;
            b = b->next;
        }
        tail = tail->next;
    }
    tail->next = (a != NULL) ? a : b;
    return dummy.next;
}

static MovieNode *merge_sort_nodes(MovieNode *head) {
    if (head == NULL || head->next == NULL) {
        return head;
    }
    MovieNode *right = split_list(head);
    MovieNode *left_sorted = merge_sort_nodes(head);
    MovieNode *right_sorted = merge_sort_nodes(right);
    return merge_sorted_lists(left_sorted, right_sorted);
}

static bool json_buf_reserve(JsonBuffer *buf, size_t extra) {
    size_t needed = buf->len + extra + 1;
    if (needed <= buf->cap) {
        return true;
    }
    size_t new_cap = (buf->cap == 0) ? 256 : buf->cap;
    while (new_cap < needed) {
        if (new_cap > ((size_t)-1) / 2) {
            return false;
        }
        new_cap *= 2;
    }
    char *resized = (char *)realloc(buf->data, new_cap);
    if (resized == NULL) {
        return false;
    }
    buf->data = resized;
    buf->cap = new_cap;
    return true;
}

static bool json_buf_append_n(JsonBuffer *buf, const char *str, size_t len) {
    if (!json_buf_reserve(buf, len)) {
        return false;
    }
    memcpy(buf->data + buf->len, str, len);
    buf->len += len;
    buf->data[buf->len] = '\0';
    return true;
}

static bool json_buf_appendf(JsonBuffer *buf, const char *fmt, ...) {
    va_list args;
    va_list args_copy;

    va_start(args, fmt);
    va_copy(args_copy, args);
    int needed = vsnprintf(NULL, 0, fmt, args);
    va_end(args);

    if (needed < 0 || !json_buf_reserve(buf, (size_t)needed)) {
        va_end(args_copy);
        return false;
    }

    vsnprintf(buf->data + buf->len, (size_t)needed + 1, fmt, args_copy);
    va_end(args_copy);
    buf->len += (size_t)needed;
    return true;
}

static bool json_buf_append_escaped_str(JsonBuffer *buf, const char *str) {
    if (!json_buf_append_n(buf, "\"", 1)) {
        return false;
    }
    for (const unsigned char *p = (const unsigned char *)str; *p != '\0'; p++) {
        const char *esc = NULL;
        size_t esc_len = 0;
        switch (*p) {
            case '"':  esc = "\\\""; esc_len = 2; break;
            case '\\': esc = "\\\\"; esc_len = 2; break;
            case '\b': esc = "\\b";  esc_len = 2; break;
            case '\f': esc = "\\f";  esc_len = 2; break;
            case '\n': esc = "\\n";  esc_len = 2; break;
            case '\r': esc = "\\r";  esc_len = 2; break;
            case '\t': esc = "\\t";  esc_len = 2; break;
            default: break;
        }
        if (esc != NULL) {
            if (!json_buf_append_n(buf, esc, esc_len)) {
                return false;
            }
        } else if (*p < 0x20) {
            if (!json_buf_appendf(buf, "\\u00%02x", *p)) {
                return false;
            }
        } else {
            if (!json_buf_append_n(buf, (const char *)p, 1)) {
                return false;
            }
        }
    }
    return json_buf_append_n(buf, "\"", 1);
}

static float sanitize_json_float(float val) {
    return isfinite(val) ? val : 0.0f;
}

static bool json_append_movie(JsonBuffer *buf, const Movie *movie) {
    float total = sanitize_json_float(movie->total_rating);
    float avg = sanitize_json_float(movie->average_rating);

    if (!json_buf_appendf(buf, "{\"id\":%d,\"name\":", movie->id)) {
        return false;
    }
    if (!json_buf_append_escaped_str(buf, movie->name)) {
        return false;
    }
    if (!json_buf_append_n(buf, ",\"genre\":", 9)) {
        return false;
    }
    if (!json_buf_append_escaped_str(buf, movie->genre)) {
        return false;
    }
    return json_buf_appendf(
        buf,
        ",\"total_rating\":%.2f,\"rating_count\":%d,\"average_rating\":%.2f}",
        (double)total,
        movie->rating_count,
        (double)avg
    );
}

static bool csv_write_escaped(FILE *fp, const char *str) {
    if (fputc('"', fp) == EOF) {
        return false;
    }
    for (const unsigned char *p = (const unsigned char *)str; *p != '\0'; p++) {
        if (*p == '"') {
            if (fputs("\"\"", fp) == EOF) return false;
        } else if (*p == '\\') {
            if (fputs("\\\\", fp) == EOF) return false;
        } else if (*p == '\n') {
            if (fputs("\\n", fp) == EOF) return false;
        } else if (*p == '\r') {
            if (fputs("\\r", fp) == EOF) return false;
        } else {
            if (fputc(*p, fp) == EOF) return false;
        }
    }
    return fputc('"', fp) != EOF;
}

static const char *csv_parse_field(const char *p, char *out, size_t out_size) {
    if (p == NULL || out == NULL || out_size == 0) {
        return NULL;
    }
    size_t len = 0;
    if (*p == '"') {
        p++;
        while (*p != '\0') {
            if (*p == '"') {
                if (p[1] == '"') {
                    if (len + 1 < out_size) out[len++] = '"';
                    p += 2;
                } else {
                    p++;
                    break;
                }
            } else if (*p == '\\' && p[1] != '\0') {
                char esc = p[1];
                char ch = esc;
                if (esc == 'n') ch = '\n';
                else if (esc == 'r') ch = '\r';
                else if (esc == '\\') ch = '\\';
                if (len + 1 < out_size) out[len++] = ch;
                p += 2;
            } else {
                if (len + 1 < out_size) out[len++] = *p;
                p++;
            }
        }
    } else {
        while (*p != '\0' && *p != ',' && *p != '\n' && *p != '\r') {
            if (len + 1 < out_size) out[len++] = *p;
            p++;
        }
    }
    out[len] = '\0';
    if (*p == ',') {
        return p + 1;
    }
    return p;
}

static MovieStatus movie_insert_record(
    MovieList *list,
    int id,
    const char *name,
    const char *genre,
    float total_rating,
    int rating_count,
    float average_rating
) {
    if (list == NULL || name == NULL || genre == NULL) {
        return MOVIE_ERR_NULL;
    }
    if (name[0] == '\0' || genre[0] == '\0') {
        return MOVIE_ERR_INVALID_ARG;
    }
    if (movie_find_by_id(list, id) != NULL) {
        return MOVIE_ERR_DUPLICATE_ID;
    }

    MovieNode *node = (MovieNode *)malloc(sizeof(MovieNode));
    if (node == NULL) {
        return MOVIE_ERR_ALLOC;
    }

    node->movie.id = id;
    snprintf(node->movie.name, sizeof(node->movie.name), "%s", name);
    snprintf(node->movie.genre, sizeof(node->movie.genre), "%s", genre);
    node->movie.total_rating = total_rating;
    node->movie.rating_count = rating_count;
    node->movie.average_rating = average_rating;
    node->next = NULL;

    if (list->tail == NULL) {
        list->head = node;
        list->tail = node;
    } else {
        list->tail->next = node;
        list->tail = node;
    }
    list->count += 1;
    return MOVIE_OK;
}

void movie_list_init(MovieList *list) {
    if (list == NULL) {
        return;
    }
    list->head = NULL;
    list->tail = NULL;
    list->count = 0;
    list->storage_path[0] = '\0';
}

void movie_list_set_storage(MovieList *list, const char *filepath) {
    if (list == NULL) {
        return;
    }
    if (filepath == NULL || filepath[0] == '\0') {
        list->storage_path[0] = '\0';
        return;
    }
    snprintf(list->storage_path, sizeof(list->storage_path), "%s", filepath);
}

MovieStatus movie_list_save(const MovieList *list, const char *filepath) {
    if (list == NULL || filepath == NULL) {
        return MOVIE_ERR_NULL;
    }
    if (filepath[0] == '\0') {
        return MOVIE_ERR_INVALID_ARG;
    }

    char tmp_path[MOVIE_PATH_MAX + 8];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", filepath);

    FILE *fp = fopen(tmp_path, "w");
    if (fp == NULL) {
        return MOVIE_ERR_IO;
    }

    if (fprintf(fp, "id,name,genre,total_rating,rating_count,average_rating\n") < 0) {
        fclose(fp);
        remove(tmp_path);
        return MOVIE_ERR_IO;
    }

    for (MovieNode *cur = list->head; cur != NULL; cur = cur->next) {
        const Movie *m = &cur->movie;
        if (fprintf(fp, "%d,", m->id) < 0 ||
            !csv_write_escaped(fp, m->name) ||
            fputc(',', fp) == EOF ||
            !csv_write_escaped(fp, m->genre) ||
            fprintf(
                fp,
                ",%.6f,%d,%.6f\n",
                (double)sanitize_json_float(m->total_rating),
                m->rating_count,
                (double)sanitize_json_float(m->average_rating)
            ) < 0) {
            fclose(fp);
            remove(tmp_path);
            return MOVIE_ERR_IO;
        }
    }

    if (fclose(fp) != 0) {
        remove(tmp_path);
        return MOVIE_ERR_IO;
    }
    if (rename(tmp_path, filepath) != 0) {
        remove(tmp_path);
        return MOVIE_ERR_IO;
    }
    return MOVIE_OK;
}

MovieStatus movie_list_load(MovieList *list, const char *filepath) {
    if (list == NULL || filepath == NULL) {
        return MOVIE_ERR_NULL;
    }
    if (filepath[0] == '\0') {
        return MOVIE_ERR_INVALID_ARG;
    }

    FILE *fp = fopen(filepath, "r");
    if (fp == NULL) {
        return (errno == ENOENT) ? MOVIE_ERR_NOT_FOUND : MOVIE_ERR_IO;
    }

    char line[1024];
    while (fgets(line, sizeof(line), fp) != NULL) {
        if (line[0] == '\0' || line[0] == '\n' || line[0] == '\r') {
            continue;
        }
        if (strncmp(line, "id,", 3) == 0) {
            continue;
        }

        char id_buf[32];
        char name_buf[MOVIE_NAME_MAX];
        char genre_buf[MOVIE_GENRE_MAX];
        char total_buf[64];
        char count_buf[32];
        char avg_buf[64];

        const char *p = line;
        p = csv_parse_field(p, id_buf, sizeof(id_buf));
        p = csv_parse_field(p, name_buf, sizeof(name_buf));
        p = csv_parse_field(p, genre_buf, sizeof(genre_buf));
        p = csv_parse_field(p, total_buf, sizeof(total_buf));
        p = csv_parse_field(p, count_buf, sizeof(count_buf));
        csv_parse_field(p, avg_buf, sizeof(avg_buf));

        if (id_buf[0] == '\0' || name_buf[0] == '\0' || genre_buf[0] == '\0') {
            continue;
        }

        int id = atoi(id_buf);
        float total = (float)atof(total_buf);
        int count = atoi(count_buf);
        float avg = (count > 0) ? (total / (float)count) : (float)atof(avg_buf);

        movie_insert_record(list, id, name_buf, genre_buf, total, count, avg);
    }

    fclose(fp);
    movie_list_set_storage(list, filepath);
    return MOVIE_OK;
}

void movie_list_free(MovieList *list) {
    if (list == NULL) {
        return;
    }
    MovieNode *cur = list->head;
    while (cur != NULL) {
        MovieNode *next = cur->next;
        free(cur);
        cur = next;
    }
    list->head = NULL;
    list->tail = NULL;
    list->count = 0;
    list->storage_path[0] = '\0';
}

MovieStatus movie_add(MovieList *list, int id, const char *name, const char *genre) {
    MovieStatus st = movie_insert_record(list, id, name, genre, 0.0f, 0, 0.0f);
    if (st != MOVIE_OK) {
        return st;
    }
    return movie_persist_if_enabled(list);
}

Movie *movie_find_by_id(const MovieList *list, int id) {
    if (list == NULL) {
        return NULL;
    }
    for (MovieNode *cur = list->head; cur != NULL; cur = cur->next) {
        if (cur->movie.id == id) {
            return &cur->movie;
        }
    }
    return NULL;
}

Movie *movie_find_by_name(const MovieList *list, const char *name) {
    if (list == NULL || name == NULL) {
        return NULL;
    }
    for (MovieNode *cur = list->head; cur != NULL; cur = cur->next) {
        if (ci_streq(cur->movie.name, name)) {
            return &cur->movie;
        }
    }
    return NULL;
}

MovieStatus movie_rate_by_id(MovieList *list, int id, float rating) {
    if (list == NULL) {
        return MOVIE_ERR_NULL;
    }
    return movie_apply_rating(list, movie_find_by_id(list, id), rating);
}

MovieStatus movie_rate_by_name(MovieList *list, const char *name, float rating) {
    if (list == NULL || name == NULL) {
        return MOVIE_ERR_NULL;
    }
    return movie_apply_rating(list, movie_find_by_name(list, name), rating);
}

Movie **movie_search_by_name(const MovieList *list, const char *query, size_t *out_count) {
    if (out_count != NULL) {
        *out_count = 0;
    }
    if (list == NULL || query == NULL || out_count == NULL || list->count == 0) {
        return NULL;
    }

    Movie **results = (Movie **)malloc(list->count * sizeof(Movie *));
    if (results == NULL) {
        return NULL;
    }

    size_t matches = 0;
    for (MovieNode *cur = list->head; cur != NULL; cur = cur->next) {
        if (ci_contains(cur->movie.name, query)) {
            results[matches++] = &cur->movie;
        }
    }

    if (matches == 0) {
        free(results);
        return NULL;
    }

    Movie **shrunk = (Movie **)realloc(results, matches * sizeof(Movie *));
    *out_count = matches;
    return (shrunk != NULL) ? shrunk : results;
}

MovieStatus movie_sort_by_rating(MovieList *list) {
    if (list == NULL) {
        return MOVIE_ERR_NULL;
    }
    if (list->count <= 1) {
        return MOVIE_OK;
    }

    list->head = merge_sort_nodes(list->head);
    MovieNode *tail = list->head;
    while (tail != NULL && tail->next != NULL) {
        tail = tail->next;
    }
    list->tail = tail;
    return MOVIE_OK;
}

Movie **movie_recommend(const MovieList *list, size_t top_n, size_t *out_count) {
    if (out_count != NULL) {
        *out_count = 0;
    }
    if (list == NULL || out_count == NULL || list->count == 0) {
        return NULL;
    }

    Movie **ranked = (Movie **)malloc(list->count * sizeof(Movie *));
    if (ranked == NULL) {
        return NULL;
    }

    size_t idx = 0;
    for (MovieNode *cur = list->head; cur != NULL; cur = cur->next) {
        ranked[idx++] = &cur->movie;
    }

    qsort(ranked, idx, sizeof(Movie *), qsort_movie_ptr_desc);

    size_t result_count = (top_n == 0 || top_n > idx) ? idx : top_n;
    if (result_count < idx) {
        Movie **shrunk = (Movie **)realloc(ranked, result_count * sizeof(Movie *));
        if (shrunk != NULL) {
            ranked = shrunk;
        }
    }

    *out_count = result_count;
    return ranked;
}

char *movie_to_json(const Movie *movie) {
    if (movie == NULL) {
        return NULL;
    }
    JsonBuffer buf = {NULL, 0, 0};
    if (!json_append_movie(&buf, movie)) {
        free(buf.data);
        return NULL;
    }
    return buf.data;
}

char *movie_list_to_json(const MovieList *list) {
    if (list == NULL) {
        return NULL;
    }
    JsonBuffer buf = {NULL, 0, 0};
    if (!json_buf_append_n(&buf, "[", 1)) {
        free(buf.data);
        return NULL;
    }
    bool first = true;
    for (MovieNode *cur = list->head; cur != NULL; cur = cur->next) {
        if (!first && !json_buf_append_n(&buf, ",", 1)) {
            free(buf.data);
            return NULL;
        }
        if (!json_append_movie(&buf, &cur->movie)) {
            free(buf.data);
            return NULL;
        }
        first = false;
    }
    if (!json_buf_append_n(&buf, "]", 1)) {
        free(buf.data);
        return NULL;
    }
    return buf.data;
}

char *movie_array_to_json(const Movie *const *movies, size_t count) {
    if (movies == NULL && count > 0) {
        return NULL;
    }
    JsonBuffer buf = {NULL, 0, 0};
    if (!json_buf_append_n(&buf, "[", 1)) {
        free(buf.data);
        return NULL;
    }
    for (size_t i = 0; i < count; i++) {
        if (movies[i] == NULL) {
            free(buf.data);
            return NULL;
        }
        if (i > 0 && !json_buf_append_n(&buf, ",", 1)) {
            free(buf.data);
            return NULL;
        }
        if (!json_append_movie(&buf, movies[i])) {
            free(buf.data);
            return NULL;
        }
    }
    if (!json_buf_append_n(&buf, "]", 1)) {
        free(buf.data);
        return NULL;
    }
    return buf.data;
}

static MovieList g_wasm_movies;
static int g_wasm_next_id = 1;
static bool g_wasm_initialized = false;

static void ensure_wasm_list(void) {
    if (!g_wasm_initialized) {
        movie_list_init(&g_wasm_movies);
        g_wasm_initialized = true;
    }
}

int EMSCRIPTEN_KEEPALIVE add_movie(const char *name, const char *genre) {
    ensure_wasm_list();
    int id = g_wasm_next_id;
    MovieStatus st = movie_add(&g_wasm_movies, id, name, genre);
    if (st != MOVIE_OK) {
        return (int)st;
    }
    g_wasm_next_id++;
    return id;
}

int EMSCRIPTEN_KEEPALIVE rate_movie(int id, float rating) {
    ensure_wasm_list();
    return (int)movie_rate_by_id(&g_wasm_movies, id, rating);
}

char * EMSCRIPTEN_KEEPALIVE get_all_movies_json(void) {
    ensure_wasm_list();
    return movie_list_to_json(&g_wasm_movies);
}

char * EMSCRIPTEN_KEEPALIVE get_recommendations_json(void) {
    ensure_wasm_list();
    size_t count = 0;
    Movie **recs = movie_recommend(&g_wasm_movies, 0, &count);
    char *json = movie_array_to_json((const Movie *const *)recs, count);
    free(recs);
    return json;
}

char * EMSCRIPTEN_KEEPALIVE search_movies_json(const char *query) {
    ensure_wasm_list();
    const char *q = (query != NULL) ? query : "";
    size_t count = 0;
    Movie **matches = movie_search_by_name(&g_wasm_movies, q, &count);
    char *json = movie_array_to_json((const Movie *const *)matches, count);
    free(matches);
    return json;
}

void EMSCRIPTEN_KEEPALIVE free_buffer(char *ptr) {
    free(ptr);
}

#ifndef MOVIE_ENGINE_H
#define MOVIE_ENGINE_H

#include <stddef.h>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#else
#define EMSCRIPTEN_KEEPALIVE
#endif

#define MOVIE_NAME_MAX 128
#define MOVIE_GENRE_MAX 64
#define MOVIE_PATH_MAX 256
#define MOVIE_DEFAULT_DB "movies.dat"
#define MOVIE_RATING_MIN 1.0f
#define MOVIE_RATING_MAX 5.0f

typedef enum MovieStatus {
    MOVIE_OK = 0,
    MOVIE_ERR_NULL = -1,
    MOVIE_ERR_INVALID_ARG = -2,
    MOVIE_ERR_DUPLICATE_ID = -3,
    MOVIE_ERR_NOT_FOUND = -4,
    MOVIE_ERR_ALLOC = -5,
    MOVIE_ERR_IO = -6
} MovieStatus;

typedef struct Movie {
    int id;
    char name[MOVIE_NAME_MAX];
    char genre[MOVIE_GENRE_MAX];
    float total_rating;
    int rating_count;
    float average_rating;
} Movie;

typedef struct MovieNode {
    Movie movie;
    struct MovieNode *next;
} MovieNode;

typedef struct MovieList {
    MovieNode *head;
    MovieNode *tail;
    size_t count;
    char storage_path[MOVIE_PATH_MAX];
} MovieList;

/** Initializes an empty MovieList. */
void movie_list_init(MovieList *list);

/** Sets the persistence file path (or NULL/empty to disable auto-save). */
void movie_list_set_storage(MovieList *list, const char *filepath);

/** Saves all movies and ratings in CSV format to filepath. */
MovieStatus movie_list_save(const MovieList *list, const char *filepath);

/** Loads movies and ratings from filepath into list and enables auto-save on that path. */
MovieStatus movie_list_load(MovieList *list, const char *filepath);

/** Frees all nodes in the list and resets it to empty. */
void movie_list_free(MovieList *list);

/** Inserts a new movie at the end of the list with zeroed rating stats. */
MovieStatus movie_add(MovieList *list, int id, const char *name, const char *genre);

/** Finds a movie by exact ID, or returns NULL if not found. */
Movie *movie_find_by_id(const MovieList *list, int id);

/** Finds a movie by exact name (case-insensitive), or returns NULL if not found. */
Movie *movie_find_by_name(const MovieList *list, const char *name);

/** Adds a rating in [1.0, 5.0] to the movie matching id and updates its average. */
MovieStatus movie_rate_by_id(MovieList *list, int id, float rating);

/** Adds a rating in [1.0, 5.0] to the movie matching name (case-insensitive) and updates its average. */
MovieStatus movie_rate_by_name(MovieList *list, const char *name, float rating);

/**
 * Linearly searches the list for movies whose name contains query (case-insensitive).
 * Returns a heap-allocated array of Movie* (caller must free the array, not the elements).
 * Sets *out_count to the number of matches; returns NULL if none match or on error.
 */
Movie **movie_search_by_name(const MovieList *list, const char *query, size_t *out_count);

/** Sorts the linked list in-place in descending order of average_rating. */
MovieStatus movie_sort_by_rating(MovieList *list);

/**
 * Returns up to top_n movie pointers sorted in descending order of average_rating
 * without mutating list order. Pass top_n == 0 to return all movies.
 * Caller must free the returned pointer array.
 */
Movie **movie_recommend(const MovieList *list, size_t top_n, size_t *out_count);

/** Formats a single Movie as a heap-allocated JSON object string. Caller must free(). */
char *movie_to_json(const Movie *movie);

/** Formats a MovieList as a heap-allocated JSON array string. Caller must free(). */
char *movie_list_to_json(const MovieList *list);

/** Formats an array of Movie pointers as a heap-allocated JSON array string. Caller must free(). */
char *movie_array_to_json(const Movie *const *movies, size_t count);

/** Emscripten/WASM exported API operating on the engine's internal MovieList. */
int EMSCRIPTEN_KEEPALIVE add_movie(const char *name, const char *genre);
int EMSCRIPTEN_KEEPALIVE rate_movie(int id, float rating);
char * EMSCRIPTEN_KEEPALIVE get_all_movies_json(void);
char * EMSCRIPTEN_KEEPALIVE get_recommendations_json(void);
char * EMSCRIPTEN_KEEPALIVE search_movies_json(const char *query);
void EMSCRIPTEN_KEEPALIVE free_buffer(char *ptr);

#endif /* MOVIE_ENGINE_H */

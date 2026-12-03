#define _POSIX_C_SOURCE 200809L

#include "movie_engine.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define DEFAULT_PORT 8080
#define MAX_HEADER_BYTES 65536
#define MAX_BODY_BYTES (1024 * 1024)
#define RECV_CHUNK 4096

static volatile sig_atomic_t g_running = 1;
static int g_server_fd = -1;
static MovieList g_movies;
static int g_next_id = 1;

static void handle_signal(int sig) {
    (void)sig;
    g_running = 0;
    if (g_server_fd >= 0) {
        close(g_server_fd);
        g_server_fd = -1;
    }
}

static bool ci_prefix(const char *str, const char *prefix) {
    while (*prefix != '\0') {
        if (*str == '\0' ||
            tolower((unsigned char)*str) != tolower((unsigned char)*prefix)) {
            return false;
        }
        str++;
        prefix++;
    }
    return true;
}

static bool send_all(int fd, const char *buf, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, buf + sent, len - sent, 0);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (n == 0) {
            return false;
        }
        sent += (size_t)n;
    }
    return true;
}

static const char *status_text(int code) {
    switch (code) {
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 413: return "Payload Too Large";
        case 500: return "Internal Server Error";
        default:  return "OK";
    }
}

static void send_response(
    int client_fd,
    int status_code,
    const char *content_type,
    const char *body,
    size_t body_len,
    bool with_cors
) {
    char header[1024];
    int header_len = snprintf(
        header,
        sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "%s"
        "Connection: close\r\n"
        "\r\n",
        status_code,
        status_text(status_code),
        content_type,
        body_len,
        with_cors
            ? "Access-Control-Allow-Origin: *\r\n"
              "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
              "Access-Control-Allow-Headers: Content-Type\r\n"
            : ""
    );
    if (header_len <= 0 || (size_t)header_len >= sizeof(header)) {
        return;
    }
    if (!send_all(client_fd, header, (size_t)header_len)) {
        return;
    }
    if (body != NULL && body_len > 0) {
        send_all(client_fd, body, body_len);
    }
}

static void send_json(int client_fd, int status_code, const char *json) {
    if (json == NULL) {
        const char *err = "{\"error\":\"Internal server error\"}";
        send_response(client_fd, 500, "application/json; charset=utf-8", err, strlen(err), true);
        return;
    }
    send_response(client_fd, status_code, "application/json; charset=utf-8", json, strlen(json), true);
}

static void send_json_error(int client_fd, int status_code, const char *message) {
    char buf[512];
    int n = snprintf(buf, sizeof(buf), "{\"error\":\"%s\"}", message);
    if (n < 0 || (size_t)n >= sizeof(buf)) {
        send_json(client_fd, status_code, "{\"error\":\"Request failed\"}");
        return;
    }
    send_json(client_fd, status_code, buf);
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void url_decode(const char *src, char *dst, size_t dst_size) {
    size_t i = 0;
    if (dst_size == 0) {
        return;
    }
    while (*src != '\0' && i + 1 < dst_size) {
        if (*src == '+') {
            dst[i++] = ' ';
            src++;
        } else if (src[0] == '%' && src[1] != '\0' && src[2] != '\0') {
            int hi = hex_val(src[1]);
            int lo = hex_val(src[2]);
            if (hi >= 0 && lo >= 0) {
                dst[i++] = (char)((hi << 4) | lo);
                src += 3;
            } else {
                dst[i++] = *src++;
            }
        } else {
            dst[i++] = *src++;
        }
    }
    dst[i] = '\0';
}

static bool query_param_get(const char *query, const char *key, char *out, size_t out_size) {
    if (query == NULL || key == NULL || out == NULL || out_size == 0) {
        return false;
    }
    size_t key_len = strlen(key);
    const char *p = query;
    while (*p != '\0') {
        const char *amp = strchr(p, '&');
        size_t pair_len = (amp != NULL) ? (size_t)(amp - p) : strlen(p);
        const char *eq = memchr(p, '=', pair_len);
        if (eq != NULL) {
            size_t klen = (size_t)(eq - p);
            if (klen == key_len && strncmp(p, key, key_len) == 0) {
                size_t vlen = pair_len - klen - 1;
                char raw[1024];
                if (vlen >= sizeof(raw)) {
                    vlen = sizeof(raw) - 1;
                }
                memcpy(raw, eq + 1, vlen);
                raw[vlen] = '\0';
                url_decode(raw, out, out_size);
                return true;
            }
        }
        if (amp == NULL) {
            break;
        }
        p = amp + 1;
    }
    return false;
}

static const char *skip_ws(const char *p) {
    while (*p != '\0' && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) {
        p++;
    }
    return p;
}

static const char *parse_json_string_token(const char *p, char *out, size_t out_size) {
    if (*p != '"') {
        return NULL;
    }
    p++;
    size_t len = 0;
    while (*p != '\0' && *p != '"') {
        char ch = *p++;
        if (ch == '\\') {
            char esc = *p++;
            if (esc == '\0') {
                return NULL;
            }
            switch (esc) {
                case '"':  ch = '"';  break;
                case '\\': ch = '\\'; break;
                case '/':  ch = '/';  break;
                case 'b':  ch = '\b'; break;
                case 'f':  ch = '\f'; break;
                case 'n':  ch = '\n'; break;
                case 'r':  ch = '\r'; break;
                case 't':  ch = '\t'; break;
                default:   ch = esc;  break;
            }
        }
        if (out != NULL && len + 1 < out_size) {
            out[len++] = ch;
        }
    }
    if (*p != '"') {
        return NULL;
    }
    if (out != NULL && out_size > 0) {
        out[len] = '\0';
    }
    return p + 1;
}

static const char *skip_json_value(const char *p) {
    p = skip_ws(p);
    if (*p == '"') {
        return parse_json_string_token(p, NULL, 0);
    }
    if (*p == '{' || *p == '[') {
        char open = *p;
        char close = (open == '{') ? '}' : ']';
        int depth = 0;
        while (*p != '\0') {
            if (*p == '"') {
                p = parse_json_string_token(p, NULL, 0);
                if (p == NULL) return NULL;
                continue;
            }
            if (*p == open) depth++;
            else if (*p == close) {
                depth--;
                if (depth == 0) return p + 1;
            }
            p++;
        }
        return NULL;
    }
    while (*p != '\0' && *p != ',' && *p != '}' && *p != ']' &&
           !isspace((unsigned char)*p)) {
        p++;
    }
    return p;
}

static const char *json_find_key_value(const char *json, const char *key) {
    if (json == NULL || key == NULL) {
        return NULL;
    }
    const char *p = skip_ws(json);
    if (*p != '{') {
        return NULL;
    }
    p++;
    while (*p != '\0') {
        p = skip_ws(p);
        if (*p == '}') {
            return NULL;
        }
        if (*p == ',') {
            p++;
            continue;
        }
        if (*p != '"') {
            return NULL;
        }
        char cur_key[128];
        p = parse_json_string_token(p, cur_key, sizeof(cur_key));
        if (p == NULL) {
            return NULL;
        }
        p = skip_ws(p);
        if (*p != ':') {
            return NULL;
        }
        p = skip_ws(p + 1);
        if (strcmp(cur_key, key) == 0) {
            return p;
        }
        p = skip_json_value(p);
        if (p == NULL) {
            return NULL;
        }
    }
    return NULL;
}

static bool json_get_string(const char *json, const char *key, char *out, size_t out_size) {
    const char *val = json_find_key_value(json, key);
    if (val == NULL || *val != '"') {
        return false;
    }
    return parse_json_string_token(val, out, out_size) != NULL;
}

static bool json_get_number(const char *json, const char *key, double *out_val) {
    const char *val = json_find_key_value(json, key);
    if (val == NULL) {
        return false;
    }
    if (*val != '-' && !isdigit((unsigned char)*val)) {
        return false;
    }
    char *endptr = NULL;
    double num = strtod(val, &endptr);
    if (endptr == val) {
        return false;
    }
    *out_val = num;
    return true;
}

static const char *mime_type_for_path(const char *path) {
    const char *dot = strrchr(path, '.');
    if (dot == NULL) return "application/octet-stream";
    if (strcmp(dot, ".html") == 0) return "text/html; charset=utf-8";
    if (strcmp(dot, ".css") == 0)  return "text/css; charset=utf-8";
    if (strcmp(dot, ".js") == 0)   return "application/javascript; charset=utf-8";
    if (strcmp(dot, ".json") == 0) return "application/json; charset=utf-8";
    if (strcmp(dot, ".svg") == 0)  return "image/svg+xml";
    if (strcmp(dot, ".png") == 0)  return "image/png";
    if (strcmp(dot, ".ico") == 0)  return "image/x-icon";
    return "application/octet-stream";
}

static bool has_path_traversal(const char *path) {
    return strstr(path, "..") != NULL || strchr(path, '\\') != NULL;
}

static void handle_static_file(int client_fd, const char *req_path) {
    if (has_path_traversal(req_path)) {
        const char *msg = "Forbidden";
        send_response(client_fd, 403, "text/plain; charset=utf-8", msg, strlen(msg), false);
        return;
    }

    const char *rel = (strcmp(req_path, "/") == 0) ? "/index.html" : req_path;
    char fs_path[512];
    int n = snprintf(fs_path, sizeof(fs_path), "./public%s", rel);
    if (n < 0 || (size_t)n >= sizeof(fs_path)) {
        const char *msg = "Not Found";
        send_response(client_fd, 404, "text/plain; charset=utf-8", msg, strlen(msg), false);
        return;
    }

    FILE *fp = fopen(fs_path, "rb");
    if (fp == NULL) {
        const char *msg = "Not Found";
        send_response(client_fd, 404, "text/plain; charset=utf-8", msg, strlen(msg), false);
        return;
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        const char *msg = "Internal Server Error";
        send_response(client_fd, 500, "text/plain; charset=utf-8", msg, strlen(msg), false);
        return;
    }
    long fsize = ftell(fp);
    if (fsize < 0 || fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        const char *msg = "Internal Server Error";
        send_response(client_fd, 500, "text/plain; charset=utf-8", msg, strlen(msg), false);
        return;
    }

    size_t len = (size_t)fsize;
    char *buf = (char *)malloc(len > 0 ? len : 1);
    if (buf == NULL) {
        fclose(fp);
        const char *msg = "Internal Server Error";
        send_response(client_fd, 500, "text/plain; charset=utf-8", msg, strlen(msg), false);
        return;
    }

    size_t read_bytes = (len > 0) ? fread(buf, 1, len, fp) : 0;
    fclose(fp);
    if (read_bytes != len) {
        free(buf);
        const char *msg = "Internal Server Error";
        send_response(client_fd, 500, "text/plain; charset=utf-8", msg, strlen(msg), false);
        return;
    }

    send_response(client_fd, 200, mime_type_for_path(fs_path), buf, len, false);
    free(buf);
}

static void handle_get_movies(int client_fd) {
    char *json = movie_list_to_json(&g_movies);
    send_json(client_fd, 200, json);
    free(json);
}

static void handle_get_recommendations(int client_fd) {
    size_t count = 0;
    Movie **recs = movie_recommend(&g_movies, 0, &count);
    if (recs == NULL && g_movies.count > 0) {
        send_json_error(client_fd, 500, "Failed to compute recommendations");
        return;
    }
    char *json = movie_array_to_json((const Movie *const *)recs, count);
    free(recs);
    send_json(client_fd, 200, json);
    free(json);
}

static void handle_get_search(int client_fd, const char *query) {
    char q[MOVIE_NAME_MAX];
    if (!query_param_get(query, "q", q, sizeof(q))) {
        send_json_error(client_fd, 400, "Missing 'q' query parameter");
        return;
    }
    size_t count = 0;
    Movie **matches = movie_search_by_name(&g_movies, q, &count);
    char *json = movie_array_to_json((const Movie *const *)matches, count);
    free(matches);
    send_json(client_fd, 200, json);
    free(json);
}

static void handle_post_movies(int client_fd, const char *body) {
    char name[MOVIE_NAME_MAX];
    char genre[MOVIE_GENRE_MAX];

    if (!json_get_string(body, "name", name, sizeof(name)) ||
        !json_get_string(body, "genre", genre, sizeof(genre))) {
        send_json_error(client_fd, 400, "JSON body must include string fields 'name' and 'genre'");
        return;
    }

    int new_id = g_next_id;
    MovieStatus st = movie_add(&g_movies, new_id, name, genre);
    if (st == MOVIE_ERR_INVALID_ARG) {
        send_json_error(client_fd, 400, "Fields 'name' and 'genre' must not be empty");
        return;
    }
    if (st != MOVIE_OK) {
        send_json_error(client_fd, 500, "Failed to add movie");
        return;
    }
    g_next_id++;

    Movie *added = movie_find_by_id(&g_movies, new_id);
    char *json = movie_to_json(added);
    send_json(client_fd, 201, json);
    free(json);
}

static void handle_post_rate(int client_fd, const char *body) {
    double rating_val = 0.0;
    if (!json_get_number(body, "rating", &rating_val)) {
        send_json_error(client_fd, 400, "JSON body must include numeric field 'rating' (1.0 - 5.0)");
        return;
    }

    double id_val = 0.0;
    char name[MOVIE_NAME_MAX];
    MovieStatus st = MOVIE_ERR_INVALID_ARG;
    Movie *target = NULL;

    if (json_get_number(body, "id", &id_val)) {
        int id = (int)id_val;
        st = movie_rate_by_id(&g_movies, id, (float)rating_val);
        if (st == MOVIE_OK) {
            target = movie_find_by_id(&g_movies, id);
        }
    } else if (json_get_string(body, "name", name, sizeof(name))) {
        st = movie_rate_by_name(&g_movies, name, (float)rating_val);
        if (st == MOVIE_OK) {
            target = movie_find_by_name(&g_movies, name);
        }
    } else {
        send_json_error(client_fd, 400, "JSON body must include 'id' or 'name'");
        return;
    }

    if (st == MOVIE_ERR_NOT_FOUND) {
        send_json_error(client_fd, 404, "Movie not found");
        return;
    }
    if (st == MOVIE_ERR_INVALID_ARG) {
        send_json_error(client_fd, 400, "Rating must be between 1.0 and 5.0");
        return;
    }
    if (st != MOVIE_OK || target == NULL) {
        send_json_error(client_fd, 500, "Failed to rate movie");
        return;
    }

    char *json = movie_to_json(target);
    send_json(client_fd, 200, json);
    free(json);
}

static size_t parse_content_length(const char *headers, size_t headers_len) {
    const char *p = headers;
    const char *end = headers + headers_len;
    while (p < end) {
        const char *line_end = memchr(p, '\n', (size_t)(end - p));
        size_t line_len = (line_end != NULL) ? (size_t)(line_end - p) : (size_t)(end - p);
        if (line_len >= 15 && ci_prefix(p, "Content-Length:")) {
            const char *val = p + 15;
            while (val < p + line_len && (*val == ' ' || *val == '\t')) {
                val++;
            }
            long parsed = strtol(val, NULL, 10);
            return (parsed > 0) ? (size_t)parsed : 0;
        }
        if (line_end == NULL) {
            break;
        }
        p = line_end + 1;
    }
    return 0;
}

static char *read_http_request(int client_fd, size_t *out_header_end, size_t *out_total_len) {
    size_t cap = RECV_CHUNK;
    size_t len = 0;
    char *buf = (char *)malloc(cap + 1);
    if (buf == NULL) {
        return NULL;
    }

    char *hdr_end_ptr = NULL;
    while (hdr_end_ptr == NULL) {
        if (len >= MAX_HEADER_BYTES) {
            free(buf);
            return NULL;
        }
        if (len + RECV_CHUNK > cap) {
            cap *= 2;
            char *next = (char *)realloc(buf, cap + 1);
            if (next == NULL) {
                free(buf);
                return NULL;
            }
            buf = next;
        }
        ssize_t n = recv(client_fd, buf + len, RECV_CHUNK, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            free(buf);
            return NULL;
        }
        if (n == 0) {
            break;
        }
        len += (size_t)n;
        buf[len] = '\0';
        hdr_end_ptr = strstr(buf, "\r\n\r\n");
    }

    if (hdr_end_ptr == NULL) {
        free(buf);
        return NULL;
    }

    size_t header_end = (size_t)(hdr_end_ptr - buf) + 4;
    size_t content_length = parse_content_length(buf, header_end);
    if (content_length > MAX_BODY_BYTES) {
        send_json_error(client_fd, 413, "Request body too large");
        free(buf);
        return NULL;
    }

    size_t needed_total = header_end + content_length;
    if (needed_total > cap) {
        char *next = (char *)realloc(buf, needed_total + 1);
        if (next == NULL) {
            free(buf);
            return NULL;
        }
        buf = next;
        cap = needed_total;
    }

    while (len < needed_total) {
        ssize_t n = recv(client_fd, buf + len, needed_total - len, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            free(buf);
            return NULL;
        }
        if (n == 0) {
            break;
        }
        len += (size_t)n;
    }

    buf[len] = '\0';
    *out_header_end = header_end;
    *out_total_len = len;
    return buf;
}

static void handle_client(int client_fd) {
    size_t header_end = 0;
    size_t total_len = 0;
    char *req = read_http_request(client_fd, &header_end, &total_len);
    if (req == NULL) {
        return;
    }

    char method[16] = {0};
    char target[1024] = {0};
    if (sscanf(req, "%15s %1023s", method, target) != 2) {
        send_json_error(client_fd, 400, "Malformed HTTP request");
        free(req);
        return;
    }

    char *qmark = strchr(target, '?');
    const char *query = "";
    if (qmark != NULL) {
        *qmark = '\0';
        query = qmark + 1;
    }
    const char *body = (total_len >= header_end) ? (req + header_end) : "";

    if (strcmp(method, "OPTIONS") == 0) {
        send_response(client_fd, 204, "text/plain; charset=utf-8", NULL, 0, true);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/movies") == 0) {
        handle_get_movies(client_fd);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/recommendations") == 0) {
        handle_get_recommendations(client_fd);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/search") == 0) {
        handle_get_search(client_fd, query);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/movies") == 0) {
        handle_post_movies(client_fd, body);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/rate") == 0) {
        handle_post_rate(client_fd, body);
    } else if (strncmp(target, "/api/", 5) == 0) {
        if (strcmp(method, "GET") != 0 && strcmp(method, "POST") != 0) {
            send_json_error(client_fd, 405, "Method not allowed");
        } else {
            send_json_error(client_fd, 404, "API endpoint not found");
        }
    } else if (strcmp(method, "GET") == 0) {
        handle_static_file(client_fd, target);
    } else {
        send_json_error(client_fd, 405, "Method not allowed");
    }

    free(req);
}

static int compute_next_id(const MovieList *list) {
    int max_id = 0;
    for (MovieNode *cur = list->head; cur != NULL; cur = cur->next) {
        if (cur->movie.id > max_id) {
            max_id = cur->movie.id;
        }
    }
    return max_id + 1;
}

static void seed_movies(void) {
    struct SeedEntry {
        const char *name;
        const char *genre;
        float rating1;
        float rating2;
    };
    static const struct SeedEntry seeds[] = {
        {"Inception", "Sci-Fi", 4.8f, 4.6f},
        {"The Dark Knight", "Action", 5.0f, 4.8f},
        {"Interstellar", "Sci-Fi", 4.7f, 4.5f},
        {"Parasite", "Thriller", 4.9f, 4.7f},
        {"Spirited Away", "Animation", 4.6f, 4.4f}
    };

    size_t n = sizeof(seeds) / sizeof(seeds[0]);
    for (size_t i = 0; i < n; i++) {
        int id = g_next_id++;
        if (movie_add(&g_movies, id, seeds[i].name, seeds[i].genre) == MOVIE_OK) {
            movie_rate_by_id(&g_movies, id, seeds[i].rating1);
            movie_rate_by_id(&g_movies, id, seeds[i].rating2);
        }
    }
}

int main(int argc, char **argv) {
    int port = DEFAULT_PORT;
    if (argc > 1) {
        int parsed = atoi(argv[1]);
        if (parsed > 0 && parsed <= 65535) {
            port = parsed;
        }
    }

    signal(SIGPIPE, SIG_IGN);
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    movie_list_init(&g_movies);
    movie_list_set_storage(&g_movies, MOVIE_DEFAULT_DB);
    if (movie_list_load(&g_movies, MOVIE_DEFAULT_DB) != MOVIE_OK || g_movies.count == 0) {
        seed_movies();
    }
    g_next_id = compute_next_id(&g_movies);

    g_server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (g_server_fd < 0) {
        perror("socket");
        movie_list_free(&g_movies);
        return 1;
    }

    int opt = 1;
    setsockopt(g_server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((uint16_t)port);

    if (bind(g_server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(g_server_fd);
        movie_list_free(&g_movies);
        return 1;
    }

    if (listen(g_server_fd, 64) < 0) {
        perror("listen");
        close(g_server_fd);
        movie_list_free(&g_movies);
        return 1;
    }

    printf("Movie server listening on http://localhost:%d\n", port);
    fflush(stdout);

    while (g_running) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int client_fd = accept(g_server_fd, (struct sockaddr *)&client_addr, &client_len);
        if (client_fd < 0) {
            if (errno == EINTR || !g_running) {
                break;
            }
            continue;
        }
        handle_client(client_fd);
        close(client_fd);
    }

    if (g_server_fd >= 0) {
        close(g_server_fd);
        g_server_fd = -1;
    }
    movie_list_free(&g_movies);
    return 0;
}

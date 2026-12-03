#include "arms.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAGIC_BYTES "ARMS"
#define FORMAT_VER  1U

typedef struct {
    char magic[4];
    uint32_t version;
    uint32_t count;
} FileHeader;

int load_records(ARMS *app, const char *filename) {
    FILE *fp = fopen(filename, "rb");
    if (!fp) {
        return 1; /* File does not exist yet; start empty */
    }

    FileHeader hdr;
    if (fread(&hdr, sizeof(hdr), 1, fp) != 1) {
        fclose(fp);
        return -1;
    }

    if (memcmp(hdr.magic, MAGIC_BYTES, 4) != 0 || hdr.version != FORMAT_VER) {
        fclose(fp);
        return -1;
    }

    if (hdr.count == 0) {
        fclose(fp);
        return 0;
    }

    size_t needed = (size_t)hdr.count;
    if (needed > app->capacity) {
        Student *resized = realloc(app->records, needed * sizeof(Student));
        if (!resized) {
            fclose(fp);
            return -1;
        }
        app->records = resized;
        app->capacity = needed;
    }

    if (fread(app->records, sizeof(Student), needed, fp) != needed) {
        fclose(fp);
        return -1;
    }
    fclose(fp);

    app->count = needed;
    if (ht_rebuild(&app->index_map, app->records, app->count) != 0) {
        return -1;
    }
    return 0;
}

int save_records(const ARMS *app, const char *filename) {
    FILE *fp = fopen(filename, "wb");
    if (!fp) {
        return -1;
    }

    FileHeader hdr;
    memcpy(hdr.magic, MAGIC_BYTES, 4);
    hdr.version = FORMAT_VER;
    hdr.count = (uint32_t)app->count;

    if (fwrite(&hdr, sizeof(hdr), 1, fp) != 1) {
        fclose(fp);
        return -1;
    }

    if (app->count > 0 && fwrite(app->records, sizeof(Student), app->count, fp) != app->count) {
        fclose(fp);
        return -1;
    }

    fclose(fp);
    return 0;
}

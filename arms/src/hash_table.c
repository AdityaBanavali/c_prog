#include "arms.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/**
 * djb2 string hash function for Student ID keys.
 */
static unsigned long hash_id(const char *str) {
    unsigned long hash = 5381;
    unsigned char c;
    while ((c = (unsigned char)*str++) != '\0') {
        hash = ((hash << 5) + hash) + c;
    }
    return hash % HASH_TABLE_SIZE;
}

void ht_init(HashTable *ht) {
    for (size_t i = 0; i < HASH_TABLE_SIZE; i++) {
        ht->buckets[i] = NULL;
    }
    ht->count = 0;
}

void ht_clear(HashTable *ht) {
    for (size_t i = 0; i < HASH_TABLE_SIZE; i++) {
        HashNode *curr = ht->buckets[i];
        while (curr != NULL) {
            HashNode *next = curr->next;
            free(curr);
            curr = next;
        }
        ht->buckets[i] = NULL;
    }
    ht->count = 0;
}

int ht_insert(HashTable *ht, const char *id, size_t index) {
    unsigned long bucket = hash_id(id);
    HashNode *curr = ht->buckets[bucket];
    while (curr != NULL) {
        if (strcmp(curr->key, id) == 0) {
            return -1; /* Duplicate Student ID */
        }
        curr = curr->next;
    }

    HashNode *node = malloc(sizeof(HashNode));
    if (!node) {
        return -2; /* Allocation failure */
    }
    snprintf(node->key, sizeof(node->key), "%s", id);
    node->index = index;
    node->next = ht->buckets[bucket];
    ht->buckets[bucket] = node;
    ht->count++;
    return 0;
}

int ht_find(const HashTable *ht, const char *id, size_t *out_index) {
    unsigned long bucket = hash_id(id);
    HashNode *curr = ht->buckets[bucket];
    while (curr != NULL) {
        if (strcmp(curr->key, id) == 0) {
            if (out_index) {
                *out_index = curr->index;
            }
            return 1;
        }
        curr = curr->next;
    }
    return 0;
}

int ht_rebuild(HashTable *ht, const Student *records, size_t count) {
    ht_clear(ht);
    for (size_t i = 0; i < count; i++) {
        if (ht_insert(ht, records[i].id, i) != 0) {
            return -1;
        }
    }
    return 0;
}

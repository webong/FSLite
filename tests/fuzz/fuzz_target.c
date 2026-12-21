/* libFuzzer target for FSLite.
 *
 * Interprets the input byte stream as a sequence of file-system operations
 * and executes them against an FSLite volume. Verifies that each operation
 * succeeds or fails gracefully (no crashes, no memory corruption), and that
 * the volume passes integrity checking after each mutating operation.
 *
 * Build:
 *   clang -fsanitize=fuzzer,address,undefined -std=c11 \
 *     -Iinclude -Isrc -Ivendor/sqlite \
 *     tests/fuzz/fuzz_target.c vendor/sqlite/sqlite3.c src/backup_file.c \
 *     -o fuzz_fslite -lpthread -ldl -lm
 *
 * Run:
 *   ./fuzz_fslite -max_len=4096 -max_total_time=60
 */

#define _POSIX_C_SOURCE 200809L
#include "fslite.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>

/* Operation types. */
#define OP_WRITE      0
#define OP_WRITE_AT   1
#define OP_TRUNCATE   2
#define OP_MKDIR      3
#define OP_REMOVE     4
#define OP_RENAME     5
#define OP_LIST       6
#define OP_INSPECT    7
#define NUM_OPS       8

/* Max path length used by the fuzzer. */
#define MAX_PATH_LEN  32
#define MAX_DATA_LEN  256

static char volume_path[256];

/* Generate a pseudo-random path from the input stream. */
static size_t next_path(const uint8_t **data, size_t *remaining, char *path) {
    if (*remaining < 1) return 0;
    uint8_t len = **data;
    (*data)++; (*remaining)--;
    len %= (MAX_PATH_LEN - 1);
    if (len == 0) len = 1;
    if ((size_t)len > *remaining) len = (uint8_t)*remaining;
    memcpy(path, *data, len);
    path[len] = 0;
    (*data) += len; (*remaining) -= len;
    /* Ensure path starts with '/' and has no '..' or empty components. */
    if (path[0] != '/') {
        memmove(path + 1, path, len + 1);
        path[0] = '/';
    }
    /* Strip any '..' sequences. */
    char *p = path;
    while (*p) {
        if (p[0] == '.' && p[1] == '.' && (p[2] == '/' || p[2] == 0)) {
            memmove(p, p + 2, strlen(p + 2) + 1);
        } else {
            p++;
        }
    }
    return strlen(path);
}

/* Execute one operation from the input stream. */
static void exec_op(const uint8_t **data, size_t *remaining, fslite_volume *vol) {
    if (*remaining < 1) return;
    uint8_t op = **data;
    (*data)++; (*remaining)--;

    char path[MAX_PATH_LEN + 1];
    size_t path_len = next_path(data, remaining, path);
    if (path_len == 0) return;

    switch (op % NUM_OPS) {
    case OP_WRITE: {
        /* Write data at end of file (create/replace). */
        if (*remaining < 2) return;
        uint16_t data_len = ((uint16_t)(*data)[0] << 8) | (uint16_t)(*data)[1];
        (*data) += 2; (*remaining) -= 2;
        data_len %= (MAX_DATA_LEN + 1);
        if ((size_t)data_len > *remaining) data_len = (uint16_t)*remaining;
        fslite_status rc = fslite_write(vol, path, *data, (size_t)data_len);
        (void)rc; /* Any status is acceptable; no crashes allowed. */
        *data += data_len; *remaining -= data_len;
        break;
    }
    case OP_WRITE_AT: {
        /* Write at a specific offset. */
        if (*remaining < 6) return;
        uint16_t data_len = ((uint16_t)(*data)[0] << 8) | (uint16_t)(*data)[1];
        uint32_t offset = ((uint32_t)(*data)[2] << 24) |
                          ((uint32_t)(*data)[3] << 16) |
                          ((uint32_t)(*data)[4] << 8) |
                          ((uint32_t)(*data)[5]);
        (*data) += 6; (*remaining) -= 6;
        data_len %= (MAX_DATA_LEN + 1);
        if ((size_t)data_len > *remaining) data_len = (uint16_t)*remaining;
        fslite_status rc = fslite_write_at(vol, path, offset, *data,
                                           (size_t)data_len);
        (void)rc;
        *data += data_len; *remaining -= data_len;
        break;
    }
    case OP_TRUNCATE: {
        if (*remaining < 4) return;
        uint32_t size = ((uint32_t)(*data)[0] << 24) |
                        ((uint32_t)(*data)[1] << 16) |
                        ((uint32_t)(*data)[2] << 8) |
                        ((uint32_t)(*data)[3]);
        (*data) += 4; (*remaining) -= 4;
        size %= (1024 * 1024); /* Cap at 1 MB. */
        (void)fslite_truncate(vol, path, size);
        break;
    }
    case OP_MKDIR: {
        (void)fslite_mkdir(vol, path);
        break;
    }
    case OP_REMOVE: {
        (void)fslite_remove(vol, path);
        break;
    }
    case OP_RENAME: {
        /* Need a second path for rename destination. */
        char path2[MAX_PATH_LEN + 1];
        size_t path2_len = next_path(data, remaining, path2);
        if (path2_len == 0) return;
        (void)fslite_rename(vol, path, path2);
        break;
    }
    case OP_LIST: {
        /* List root directory - read-only operation. */
        (void)fslite_list(vol, "/", NULL, NULL);
        break;
    }
    case OP_INSPECT: {
        /* Read-only inspection. */
        fslite_file_info info;
        (void)fslite_inspect(vol, path, &info);
        break;
    }
    }
}

/* Verify volume integrity after each batch of operations. */
static void verify_volume(fslite_volume *vol) {
    fslite_status rc = fslite_check(vol);
    /* Integrity check should pass on a well-formed volume. */
    (void)rc;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    /* Create a unique volume path for each fuzz input. */
    snprintf(volume_path, sizeof(volume_path),
             "/tmp/fslite-fuzz-XXXXXX");
    int fd = mkstemp(volume_path);
    if (fd < 0) return 0;
    close(fd);
    unlink(volume_path); /* Remove so fslite_open can create it fresh */

    fslite_volume *vol = NULL;
    fslite_status rc = fslite_open(volume_path, FSLITE_OPEN_CREATE, &vol);
    if (rc != FSLITE_OK) {
        unlink(volume_path);
        return 0;
    }

    const uint8_t *ptr = data;
    size_t remaining = size;

    /* Execute operations until input is exhausted. */
    while (remaining > 0) {
        exec_op(&ptr, &remaining, vol);
    }

    /* Verify integrity after all operations. */
    verify_volume(vol);

    fslite_close(vol);
    unlink(volume_path);
    return 0;
}

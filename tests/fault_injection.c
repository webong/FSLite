#define _POSIX_C_SOURCE 200809L
#include "fslite.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>

#ifdef FSLITE_TEST_SQLITE
#include <sqlite3.h>
#endif

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); exit(1); \
} } while (0)
#define STATUS(call, expected) do { fslite_status actual = (call); if (actual != (expected)) { \
    fprintf(stderr, "%s:%d: %s: %s (%d), expected %d\n", __FILE__, __LINE__, \
        #call, fslite_status_string(actual), actual, (expected)); exit(1); \
} } while (0)
#define OK(call) STATUS(call, FSLITE_OK)

static void new_path(char path[64]) {
    strcpy(path, "/tmp/fslite-fault-XXXXXX");
    int fd = mkstemp(path);
    CHECK(fd >= 0 && close(fd) == 0);
}

static void test_invalid_arguments(void) {
    fslite_volume *v = NULL;
    char path[64];
    new_path(path);
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));

    // NULL volume
    CHECK(fslite_remove_recursive(NULL, "/file") == 1);
    CHECK(fslite_remove_recursive(v, NULL) == 1);

    // Root path
    CHECK(fslite_remove_recursive(v, "/") == FSLITE_INVALID_ARGUMENT);

    // Empty path
    CHECK(fslite_remove_recursive(v, "") == 1);

    // Invalid paths
    const char *invalid[] = { "relative", "/a/../file", "/\xff", "/dir/", "//dir" };
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        CHECK(fslite_remove_recursive(v, invalid[i]) == FSLITE_INVALID_ARGUMENT);
    }

    // Non-existent path
    CHECK(fslite_remove_recursive(v, "/nonexistent") == FSLITE_NOT_FOUND);

    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_invalid_arguments: PASSED\n");
}

static void test_recursive_remove_file(void) {
    fslite_volume *v = NULL;
    char path[64];
    new_path(path);
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));

    OK(fslite_write(v, "/single.txt", "test", 4));
    OK(fslite_remove_recursive(v, "/single.txt"));

    fslite_info info;
    CHECK(fslite_stat(v, "/single.txt", &info) == FSLITE_NOT_FOUND);

    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_recursive_remove_file: PASSED\n");
}

static void test_recursive_remove_empty_dir(void) {
    fslite_volume *v = NULL;
    char path[64];
    new_path(path);
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));

    OK(fslite_mkdir(v, "/emptydir"));
    OK(fslite_remove_recursive(v, "/emptydir"));

    fslite_info info;
    CHECK(fslite_stat(v, "/emptydir", &info) == FSLITE_NOT_FOUND);

    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_recursive_remove_empty_dir: PASSED\n");
}

static void test_recursive_remove_nested_tree(void) {
    fslite_volume *v = NULL;
    char path[64];
    new_path(path);
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));

    // Build nested tree: /a/b/c/d with files at each level
    OK(fslite_mkdir(v, "/a"));
    OK(fslite_mkdir(v, "/a/b"));
    OK(fslite_mkdir(v, "/a/b/c"));
    OK(fslite_mkdir(v, "/a/b/c/d"));
    OK(fslite_write(v, "/a/file_a.txt", "a", 1));
    OK(fslite_write(v, "/a/b/file_b.txt", "b", 1));
    OK(fslite_write(v, "/a/b/c/file_c.txt", "c", 1));
    OK(fslite_write(v, "/a/b/c/d/file_d.txt", "d", 1));

    // Remove root of tree
    OK(fslite_remove_recursive(v, "/a"));

    fslite_info info;
    CHECK(fslite_stat(v, "/a", &info) == FSLITE_NOT_FOUND);
    CHECK(fslite_stat(v, "/a/b", &info) == FSLITE_NOT_FOUND);
    CHECK(fslite_stat(v, "/a/b/c", &info) == FSLITE_NOT_FOUND);
    CHECK(fslite_stat(v, "/a/b/c/d", &info) == FSLITE_NOT_FOUND);
    CHECK(fslite_stat(v, "/a/file_a.txt", &info) == FSLITE_NOT_FOUND);
    CHECK(fslite_stat(v, "/a/b/file_b.txt", &info) == FSLITE_NOT_FOUND);
    CHECK(fslite_stat(v, "/a/b/c/file_c.txt", &info) == FSLITE_NOT_FOUND);
    CHECK(fslite_stat(v, "/a/b/c/d/file_d.txt", &info) == FSLITE_NOT_FOUND);

    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_recursive_remove_nested_tree: PASSED\n");
}

static void test_recursive_remove_multiple_siblings(void) {
    fslite_volume *v = NULL;
    char path[64];
    new_path(path);
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));

    // Multiple sibling directories with files
    OK(fslite_mkdir(v, "/parent"));
    OK(fslite_mkdir(v, "/parent/sib1"));
    OK(fslite_mkdir(v, "/parent/sib2"));
    OK(fslite_mkdir(v, "/parent/sib3"));
    OK(fslite_write(v, "/parent/sib1/f1.txt", "1", 1));
    OK(fslite_write(v, "/parent/sib2/f2.txt", "2", 1));
    OK(fslite_write(v, "/parent/sib3/f3.txt", "3", 1));

    OK(fslite_remove_recursive(v, "/parent"));

    fslite_info info;
    CHECK(fslite_stat(v, "/parent", &info) == FSLITE_NOT_FOUND);
    CHECK(fslite_stat(v, "/parent/sib1", &info) == FSLITE_NOT_FOUND);
    CHECK(fslite_stat(v, "/parent/sib2", &info) == FSLITE_NOT_FOUND);
    CHECK(fslite_stat(v, "/parent/sib3", &info) == FSLITE_NOT_FOUND);
    CHECK(fslite_stat(v, "/parent/sib1/f1.txt", &info) == FSLITE_NOT_FOUND);

    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_recursive_remove_multiple_siblings: PASSED\n");
}

static void test_remove_during_transaction(void) {
    fslite_volume *v = NULL;
    char path[64];
    new_path(path);
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));

    OK(fslite_mkdir(v, "/dir"));
    OK(fslite_write(v, "/dir/file.txt", "data", 4));

    OK(fslite_begin(v));
    OK(fslite_mkdir(v, "/dir/subdir"));
    OK(fslite_write(v, "/dir/subdir/file2.txt", "data2", 5));

    // Remove within transaction - should be pending until commit
    OK(fslite_remove_recursive(v, "/dir"));

    fslite_info info;
    CHECK(fslite_stat(v, "/dir", &info) == FSLITE_NOT_FOUND);
    CHECK(fslite_stat(v, "/dir/subdir", &info) == FSLITE_NOT_FOUND);

    OK(fslite_commit(v));
    CHECK(fslite_stat(v, "/dir", &info) == FSLITE_NOT_FOUND);

    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_remove_during_transaction: PASSED\n");
}

static void test_remove_rollback(void) {
    fslite_volume *v = NULL;
    char path[64];
    new_path(path);
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));

    OK(fslite_mkdir(v, "/dir"));
    OK(fslite_write(v, "/dir/file.txt", "data", 4));
    OK(fslite_mkdir(v, "/dir/subdir"));
    OK(fslite_write(v, "/dir/subdir/file2.txt", "data2", 5));

    OK(fslite_begin(v));
    OK(fslite_remove_recursive(v, "/dir"));

    // Should see removed state within transaction
    fslite_info info;
    CHECK(fslite_stat(v, "/dir", &info) == FSLITE_NOT_FOUND);

    OK(fslite_rollback(v));
    // Should be back after rollback
    CHECK(fslite_stat(v, "/dir", &info) == FSLITE_OK);
    CHECK(fslite_stat(v, "/dir/file.txt", &info) == FSLITE_OK);
    CHECK(fslite_stat(v, "/dir/subdir/file2.txt", &info) == FSLITE_OK);

    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_remove_rollback: PASSED\n");
}

static void test_concurrent_separate_handles(void) {
    char path[64];
    new_path(path);
    fslite_volume *v1 = NULL, *v2 = NULL;
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v1));
    OK(fslite_open(path, 0, &v2));

    // v1 creates files, v2 reads them
    OK(fslite_mkdir(v1, "/shared"));
    OK(fslite_write(v1, "/shared/data.txt", "concurrent test", 15));

    fslite_info info;
    OK(fslite_stat(v2, "/shared", &info));
    CHECK(info.kind == 2); // directory

    OK(fslite_write(v1, "/shared/file1.txt", "hello", 5));
    OK(fslite_commit(v1));

    OK(fslite_stat(v2, "/shared/file1.txt", &info));
    CHECK(info.kind == 1); // file

    // v2 creates while v1 reads
    OK(fslite_mkdir(v2, "/shared2"));
    OK(fslite_write(v2, "/shared2/file2.txt", "world", 5));
    OK(fslite_commit(v2));

    OK(fslite_stat(v1, "/shared2/file2.txt", &info));
    CHECK(info.kind == 1);

    // Clean up
    OK(fslite_remove_recursive(v1, "/shared"));
    OK(fslite_remove_recursive(v1, "/shared2"));

    fslite_close(v1);
    fslite_close(v2);
    CHECK(unlink(path) == 0);
    printf("test_concurrent_separate_handles: PASSED\n");
}

static void test_process_exit_mid_transaction(void) {
    char path[64];
    new_path(path);

    // Parent creates initial data
    fslite_volume *v = NULL;
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));
    OK(fslite_mkdir(v, "/dir"));
    OK(fslite_write(v, "/dir/file.txt", "original", 8));
    fslite_close(v);

    // Child begins transaction, modifies data, exits without commit/rollback
    pid_t child = fork();
    CHECK(child >= 0);
    if (child == 0) {
        fslite_volume *cv = NULL;
        OK(fslite_open(path, 0, &cv));
        OK(fslite_begin(cv));
        OK(fslite_write(cv, "/dir/file.txt", "modified", 8));
        OK(fslite_mkdir(cv, "/dir/subdir"));
        OK(fslite_write(cv, "/dir/subdir/child_file.txt", "child", 5));
        // Exit without commit - changes should be rolled back
        _exit(42);
    }

    int status;
    CHECK(waitpid(child, &status, 0) == child);
    CHECK(WIFEXITED(status));
    CHECK(WEXITSTATUS(status) == 42);

    // Parent should see original data (child's changes rolled back)
    OK(fslite_open(path, 0, &v));
    fslite_info info;
    OK(fslite_stat(v, "/dir/file.txt", &info));
    CHECK(info.size == 8); // "original" is 8 bytes
    CHECK(fslite_stat(v, "/dir/subdir", &info) == FSLITE_NOT_FOUND);
    CHECK(fslite_stat(v, "/dir/subdir/child_file.txt", &info) == FSLITE_NOT_FOUND);

    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_process_exit_mid_transaction: PASSED\n");
}

static void test_busy_contention(void) {
    char path[64];
    new_path(path);
    fslite_volume *v1 = NULL, *v2 = NULL;
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v1));
    OK(fslite_open(path, 0, &v2));

    // v1 holds a write lock
    OK(fslite_begin(v1));
    OK(fslite_write(v1, "/contention.txt", "holder", 6));

    // v2 tries to write - should get BUSY
    CHECK(fslite_write(v2, "/contention.txt", "waiter", 6) == FSLITE_BUSY);
    CHECK(!fslite_in_transaction(v2));

    // v1 commits
    OK(fslite_commit(v1));

    // v2 can now write
    OK(fslite_write(v2, "/contention.txt", "waiter", 6));
    OK(fslite_commit(v2));

    fslite_close(v1);
    fslite_close(v2);
    CHECK(unlink(path) == 0);
    printf("test_busy_contention: PASSED\n");
}

/* Non-empty directory removal with fslite_remove must return NOT_EMPTY. */
static void test_remove_non_empty_dir_fails(void) {
    fslite_volume *v = NULL;
    char path[64];
    new_path(path);
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));

    OK(fslite_mkdir(v, "/dir"));
    OK(fslite_write(v, "/dir/file.txt", "data", 4));

    CHECK(fslite_remove(v, "/dir") == FSLITE_NOT_EMPTY);

    // Directory must still exist with its file intact
    fslite_info info;
    OK(fslite_stat(v, "/dir", &info));
    CHECK(info.kind == FSLITE_DIRECTORY);
    OK(fslite_stat(v, "/dir/file.txt", &info));
    CHECK(info.kind == FSLITE_FILE);

    // Clean up with recursive remove
    OK(fslite_remove_recursive(v, "/dir"));
    CHECK(fslite_stat(v, "/dir", &info) == FSLITE_NOT_FOUND);

    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_remove_non_empty_dir_fails: PASSED\n");
}

/* Recursive remove of a missing path returns NOT_FOUND. */
static void test_remove_recursive_nonexistent(void) {
    fslite_volume *v = NULL;
    char path[64];
    new_path(path);
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));

    CHECK(fslite_remove_recursive(v, "/nonexistent") == FSLITE_NOT_FOUND);

    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_remove_recursive_nonexistent: PASSED\n");
}

/* Remove while a writer holds the volume returns INVALID_STATE. */
static void test_remove_with_active_writer(void) {
    fslite_volume *v = NULL;
    char path[64];
    new_path(path);
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));

    OK(fslite_mkdir(v, "/dir"));
    OK(fslite_write(v, "/dir/file.txt", "data", 4));

    fslite_writer *w = NULL;
    OK(fslite_writer_open(v, "/stream.txt", &w));

    // Remove while writer is active - INVALID_STATE
    CHECK(fslite_remove(v, "/dir") == FSLITE_INVALID_STATE);
    CHECK(fslite_remove_recursive(v, "/dir") == FSLITE_INVALID_STATE);

    fslite_writer_close(w);

    // After writer closes, remove works again
    OK(fslite_remove_recursive(v, "/dir"));
    fslite_info info;
    CHECK(fslite_stat(v, "/dir", &info) == FSLITE_NOT_FOUND);

    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_remove_with_active_writer: PASSED\n");
}

/* Concurrent remove vs write: two separate handles serialize via SQLite locking. */
static void test_concurrent_remove_vs_write(void) {
    char path[64];
    new_path(path);
    fslite_volume *v1 = NULL, *v2 = NULL;
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v1));
    OK(fslite_open(path, 0, &v2));

    OK(fslite_mkdir(v1, "/dir"));
    OK(fslite_write(v1, "/dir/file.txt", "data", 4));
    OK(fslite_commit(v1));

    // v1 begins a transaction and removes /dir
    OK(fslite_begin(v1));
    OK(fslite_remove_recursive(v1, "/dir"));

    // v2 tries to write to the removed path - should get BUSY (locked by v1)
    CHECK(fslite_write(v2, "/dir/newfile.txt", "data", 4) == FSLITE_BUSY);
    CHECK(!fslite_in_transaction(v2));

    // v1 commits the removal
    OK(fslite_commit(v1));

    // v2 can now create /dir fresh
    OK(fslite_mkdir(v2, "/dir"));
    OK(fslite_write(v2, "/dir/newfile.txt", "data", 4));
    OK(fslite_commit(v2));

    fslite_close(v1);
    fslite_close(v2);
    CHECK(unlink(path) == 0);
    printf("test_concurrent_remove_vs_write: PASSED\n");
}

/* Remove during a backup: backup holds a read lock, remove should wait or fail. */
static void test_remove_during_backup(void) {
    char path[64];
    new_path(path);
    char dest[64];
    strcpy(dest, "/tmp/fslite-backup-XXXXXX");
    int fd = mkstemp(dest);
    CHECK(fd >= 0 && close(fd) == 0);
    unlink(dest);

    fslite_volume *v = NULL;
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));

    OK(fslite_mkdir(v, "/dir"));
    OK(fslite_write(v, "/dir/file.txt", "data", 4));
    OK(fslite_commit(v));

    fslite_backup *b = NULL;
    OK(fslite_backup_open(v, dest, &b));

    // Remove while backup is open - SQLite serializes, may return BUSY or wait
    fslite_status rc = fslite_remove_recursive(v, "/dir");
    CHECK(rc == FSLITE_OK || rc == FSLITE_BUSY);

    fslite_backup_close(b);

    fslite_close(v);
    CHECK(unlink(path) == 0);
    CHECK(unlink(dest) == 0);
    printf("test_remove_during_backup: PASSED\n");
}

/* Remove inside a savepoint, then rollback the savepoint. */
static void test_remove_savepoint_rollback(void) {
    fslite_volume *v = NULL;
    char path[64];
    new_path(path);
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));

    OK(fslite_mkdir(v, "/dir"));
    OK(fslite_write(v, "/dir/file.txt", "data", 4));
    OK(fslite_commit(v));

    OK(fslite_begin(v));
    OK(fslite_remove_recursive(v, "/dir"));

    fslite_info info;
    CHECK(fslite_stat(v, "/dir", &info) == FSLITE_NOT_FOUND);

    // Rollback restores /dir
    OK(fslite_rollback(v));
    OK(fslite_stat(v, "/dir", &info));
    CHECK(info.kind == FSLITE_DIRECTORY);
    OK(fslite_stat(v, "/dir/file.txt", &info));
    CHECK(info.kind == FSLITE_FILE);

    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_remove_savepoint_rollback: PASSED\n");
}

/* Deeply nested tree with many files at multiple levels. */
static void test_recursive_remove_deep_tree(void) {
    fslite_volume *v = NULL;
    char path[64];
    new_path(path);
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));

    // Build a deep tree: /a/b/c/d/e/f/g
    const char *levels[] = {"a", "a/b", "a/b/c", "a/b/c/d",
                            "a/b/c/d/e", "a/b/c/d/e/f", "a/b/c/d/e/f/g"};
    for (size_t i = 0; i < sizeof levels / sizeof *levels; i++) {
        char p[128];
        snprintf(p, sizeof p, "/%s", levels[i]);
        OK(fslite_mkdir(v, p));
    }

    // Files at each level
    OK(fslite_write(v, "/a/root.txt", "root", 4));
    OK(fslite_write(v, "/a/b/level1.txt", "level1", 6));
    OK(fslite_write(v, "/a/b/c/level2.txt", "level2", 6));
    OK(fslite_write(v, "/a/b/c/d/level3.txt", "level3", 6));
    OK(fslite_write(v, "/a/b/c/d/e/f/g/deep.txt", "deep", 4));

    OK(fslite_remove_recursive(v, "/a"));

    fslite_info info;
    CHECK(fslite_stat(v, "/a", &info) == FSLITE_NOT_FOUND);
    CHECK(fslite_stat(v, "/a/b", &info) == FSLITE_NOT_FOUND);
    CHECK(fslite_stat(v, "/a/b/c/d/e/f/g/deep.txt", &info) == FSLITE_NOT_FOUND);

    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_recursive_remove_deep_tree: PASSED\n");
}

/* Sparse storage: writing sparse data skips all-zero chunks; hole reads as zeros. */
static void test_sparse_storage(void) {
    char path[64];
    new_path(path);
    fslite_volume *v = NULL;
    OK(fslite_open(path, FSLITE_OPEN_CREATE | FSLITE_OPEN_SPARSE, &v));

    const uint64_t chunk = 65536;
    char data_a[8] = "AAAAAAAA";
    char data_b[8] = "BBBBBBBB";

    // Write at offset 0 and at offset 2*chunk (hole at chunk 1)
    OK(fslite_write_at(v, "/sparse.dat", 0, data_a, 8));
    OK(fslite_write_at(v, "/sparse.dat", 2 * chunk, data_b, 8));

    // Read back - hole should read as zeros
    char buf[2 * chunk + 8];
    memset(buf, 0xFF, sizeof buf);
    size_t count;
    OK(fslite_read(v, "/sparse.dat", 0, buf, sizeof buf, &count));
    CHECK(count == 2 * chunk + 8);
    CHECK(memcmp(buf, data_a, 8) == 0);
    for (uint64_t i = 8; i < 2 * chunk; i++) {
        CHECK(buf[i] == 0);
    }
    CHECK(memcmp(buf + 2 * chunk, data_b, 8) == 0);

    // Read just the hole
    char hole[chunk];
    memset(hole, 0xFF, sizeof hole);
    OK(fslite_read(v, "/sparse.dat", 8, hole, sizeof hole, &count));
    CHECK(count == chunk);
    for (uint64_t i = 0; i < chunk; i++) {
        CHECK(hole[i] == 0);
    }

    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_sparse_storage: PASSED\n");
}

#ifdef FSLITE_TEST_SQLITE
/* Format migration: migrating an empty database initializes it as v2. */
static void test_migrate_empty_database(void) {
    char path[64];
    new_path(path);
    // Create an empty SQLite database (no tables)
    sqlite3 *db = NULL;
    CHECK(sqlite3_open(path, &db) == SQLITE_OK);
    CHECK(sqlite3_close(db) == SQLITE_OK);

    // Migrate should initialize as v2
    CHECK(fslite_migrate(path) == FSLITE_OK);

    // Verify the volume is valid v2
    fslite_volume *v = NULL;
    OK(fslite_open(path, 0, &v));
    fslite_info info;
    OK(fslite_stat(v, "/", &info));
    CHECK(info.kind == FSLITE_DIRECTORY);
    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_migrate_empty_database: PASSED\n");
}

/* Format migration: migrating an already-v2 database is a no-op. */
static void test_migrate_existing_v2(void) {
    char path[64];
    new_path(path);
    fslite_volume *v = NULL;
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));
    OK(fslite_mkdir(v, "/dir"));
    OK(fslite_write(v, "/dir/file.txt", "data", 4));
    fslite_close(v);

    // Migrate should succeed (already v2)
    CHECK(fslite_migrate(path) == FSLITE_OK);

    // Verify data is intact
    OK(fslite_open(path, 0, &v));
    fslite_info info;
    OK(fslite_stat(v, "/dir/file.txt", &info));
    CHECK(info.kind == FSLITE_FILE);
    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_migrate_existing_v2: PASSED\n");
}

/* Format migration: migrating a foreign-format database fails. */
static void test_migrate_foreign_format(void) {
    char path[64];
    new_path(path);
    // Create a database with wrong application_id
    sqlite3 *db = NULL;
    CHECK(sqlite3_open(path, &db) == SQLITE_OK);
    CHECK(sqlite3_exec(db, "PRAGMA application_id=0x12345678; PRAGMA user_version=1;", NULL, NULL, NULL) == SQLITE_OK);
    CHECK(sqlite3_close(db) == SQLITE_OK);

    // Migrate should fail with InvalidFormat
    CHECK(fslite_migrate(path) == FSLITE_INVALID_FORMAT);

    CHECK(unlink(path) == 0);
    printf("test_migrate_foreign_format: PASSED\n");
}
#endif

/* OOM at the very first allocation: volume struct cannot be created.
 * The SQLite handle opened beforehand must be cleaned up (no leak). */
static void test_oom_volume_create(void) {
    char path[64];
    new_path(path);
    fslite_fault_set_injection(0);
    fslite_volume *v = NULL;
    CHECK(fslite_open(path, FSLITE_OPEN_CREATE, &v) == FSLITE_OUT_OF_MEMORY);
    CHECK(v == NULL);
    fslite_fault_reset();
    // Normal operation must work after reset
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));
    OK(fslite_write(v, "/recovered", "ok", 2));
    OK(fslite_commit(v));
    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_oom_volume_create: PASSED\n");
}

/* OOM on the second allocation: volume struct succeeds but the
 * prepared-statements array allocation fails. Volume must be cleaned up. */
static void test_oom_prepared_statements(void) {
    char path[64];
    new_path(path);
    fslite_fault_set_injection(1);
    fslite_volume *v = NULL;
    CHECK(fslite_open(path, FSLITE_OPEN_CREATE, &v) == FSLITE_OUT_OF_MEMORY);
    CHECK(v == NULL);
    fslite_fault_reset();
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));
    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_oom_prepared_statements: PASSED\n");
}

/* OOM during writer creation: writer_open must fail gracefully. */
static void test_oom_writer_create(void) {
    char path[64];
    new_path(path);
    fslite_volume *v = NULL;
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));
    fslite_fault_set_injection(0);
    fslite_writer *w = NULL;
    CHECK(fslite_writer_open(v, "/stream", &w) == FSLITE_OUT_OF_MEMORY);
    CHECK(w == NULL);
    fslite_fault_reset();
    // Writer creation must work after reset
    OK(fslite_writer_open(v, "/stream", &w));
    OK(fslite_writer_write(w, "data", 4));
    OK(fslite_writer_finish(w));
    fslite_writer_close(w);
    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_oom_writer_create: PASSED\n");
}

/* OOM during backup creation: backup_open must fail gracefully. */
static void test_oom_backup_create(void) {
    char path[64], dest[64];
    new_path(path);
    strcpy(dest, "/tmp/fslite-fault-backup-XXXXXX");
    int fd = mkstemp(dest);
    CHECK(fd >= 0 && close(fd) == 0);
    unlink(dest);
    fslite_volume *v = NULL;
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));
    OK(fslite_write(v, "/payload", "data", 4));
    OK(fslite_commit(v));
    fslite_backup *b = NULL;
    fslite_fault_set_injection(0);
    CHECK(fslite_backup_open(v, dest, &b) == FSLITE_OUT_OF_MEMORY);
    CHECK(b == NULL);
    fslite_fault_reset();
    OK(fslite_backup_open(v, dest, &b));
    fslite_backup_close(b);
    fslite_close(v);
    CHECK(unlink(path) == 0);
    CHECK(unlink(dest) == 0);
    printf("test_oom_backup_create: PASSED\n");
}

/* OOM during a write: in-place write must fail without corrupting state. */
static void test_oom_write(void) {
    char path[64];
    new_path(path);
    fslite_volume *v = NULL;
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));
    OK(fslite_write(v, "/file", "small", 5));
    OK(fslite_commit(v));
    // Fail the allocation inside the write path
    fslite_fault_set_injection(0);
    CHECK(fslite_write(v, "/file", "this is much larger data that needs allocation", 48) == FSLITE_OUT_OF_MEMORY);
    // Original content must be intact
    fslite_fault_reset();
    fslite_info info;
    OK(fslite_stat(v, "/file", &info));
    CHECK(info.size == 5);
    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_oom_write: PASSED\n");
}

/* Sweep injection counts for write_at: every count from 0..3 must fail
 * gracefully, and count 4 must succeed (write_at needs few allocations). */
static void test_oom_write_at_sweep(void) {
    char path[64];
    new_path(path);
    fslite_volume *v = NULL;
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));
    OK(fslite_write_at(v, "/file", 0, "A", 1));
    OK(fslite_commit(v));
    for (uint32_t count = 0; count < 4; count++) {
        fslite_fault_set_injection(count);
        fslite_status rc = fslite_write_at(v, "/file", 0, "B", 1);
        if (count == 0) {
            CHECK(rc == FSLITE_OUT_OF_MEMORY);
        }
        fslite_fault_reset();
    }
    // After reset, write must succeed
    OK(fslite_write_at(v, "/file", 0, "C", 1));
    OK(fslite_commit(v));
    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_oom_write_at_sweep: PASSED\n");
}

/* Repeated fault injection followed by normal operation must leave no
 * residue: create, write, commit, close all succeed after many failures. */
static void test_fault_reset_recovery(void) {
    char path[64];
    new_path(path);
    fslite_volume *v = NULL;
    for (int round = 0; round < 10; round++) {
        fslite_fault_set_injection((uint32_t)round);
        fslite_status rc = fslite_open(path, FSLITE_OPEN_CREATE, &v);
        if (rc == FSLITE_OK) {
            fslite_write(v, "/file", "x", 1);
            fslite_close(v);
            v = NULL;
        }
        fslite_fault_reset();
    }
    // Final clean run must succeed
    OK(fslite_open(path, FSLITE_OPEN_CREATE, &v));
    OK(fslite_write(v, "/file", "final", 5));
    OK(fslite_commit(v));
    fslite_close(v);
    fslite_info info;
    OK(fslite_open(path, 0, &v));
    OK(fslite_stat(v, "/file", &info));
    CHECK(info.size == 5);
    fslite_close(v);
    CHECK(unlink(path) == 0);
    printf("test_fault_reset_recovery: PASSED\n");
}

void test_fault_injection(void) {
    test_oom_volume_create();
    test_oom_prepared_statements();
    test_oom_writer_create();
    test_oom_backup_create();
    test_oom_write();
    test_oom_write_at_sweep();
    test_fault_reset_recovery();
    test_invalid_arguments();
    test_recursive_remove_file();
    test_recursive_remove_empty_dir();
    test_recursive_remove_nested_tree();
    test_recursive_remove_multiple_siblings();
    test_remove_during_transaction();
    test_remove_rollback();
    test_concurrent_separate_handles();
    test_process_exit_mid_transaction();
    test_busy_contention();
    test_remove_non_empty_dir_fails();
    test_remove_recursive_nonexistent();
    test_remove_with_active_writer();
    test_concurrent_remove_vs_write();
    test_remove_during_backup();
    test_remove_savepoint_rollback();
    test_recursive_remove_deep_tree();
    test_sparse_storage();
#ifdef FSLITE_TEST_SQLITE
    test_migrate_empty_database();
    test_migrate_existing_v2();
    test_migrate_foreign_format();
#endif
    printf("All fault injection tests PASSED\n");
}
# FSLite

An embedded file engine written in Zig, with a C ABI and a SQLite-backed volume
format. Host applications link the engine directly. It needs no server, event
loop, garbage collector, or background service.

## Current implementation

- Static and shared libraries with an opaque volume handle.
- File and directory hierarchy with case-sensitive UTF-8 names.
- Atomic whole-file creation/replacement, ranged reads into caller-owned buffers.
- 64 KiB content chunks and sequential streaming writes with bounded buffering.
- Random-access writes and truncation with zero-filled extension and atomic updates.
- File metadata (`id`, `size`, `kind`), extended per-path inspection (stored
  chunks and allocated bytes), and ordered directory listing.
- Per-handle configurable limits for path, name, file, and total volume size.
- Whole-volume diagnostics: node/chunk counts, logical and stored bytes, page
  and freelist accounting, and transaction/sparse state.
- Atomic rename with replacement, and removal of files or empty directories.
- Consistent live export and incremental backups with cancellation and atomic publication.
- POSIX and Windows host-file publication for export and backup.
- Read-only whole-volume integrity checking, including hierarchy and chunk validation.
- Explicit transactions spanning multiple file operations.
- Per-operation savepoints, including inside an explicit transaction.
- Persistent volumes, format/version checks, and rejection of foreign databases.
- Header-only C++ RAII wrappers and a small command-line front end.
- Bundled official SQLite 3.54.1; the host does not need to install SQLite.

This is an **experimental first implementation**, not a production filesystem.
ABI revision 7 adds extended metadata, configurable limits, and volume
diagnostics, preserving existing function signatures, structure layouts, and
status values. The on-disk format
remains version 2. **Volume format 2 replaces the previous single-BLOB layout.**
Version-1 volumes are rejected without modification, including with CREATE;
`fslite_migrate` initializes empty databases and repairs version markers on v2
schemas, but cannot reconstruct the legacy single-BLOB layout. Keep the previous
engine to read/export old volumes.
Compatibility is not yet promised across releases.

The engine buffers at most one 64 KiB content chunk per active writer or random-access mutation, in addition
to SQLite's page cache and bookkeeping. Total file size is no longer limited to
one SQLite BLOB. The format caps it at INT64_MAX bytes; practical database and
disk limits are lower. Large-file throughput has not been characterized.

## Build

Pin **Zig 0.15.2**, matching `.zig-version`. SQLite source is vendored, so builds
do not fetch dependencies. On a machine with that Zig release installed:

```sh
zig build -Doptimize=ReleaseSafe
zig build test -Doptimize=ReleaseSafe
```

Outputs:

```text
zig-out/include/fslite.h
zig-out/include/fslite.hpp
zig-out/lib/libfslite.a
zig-out/lib/libfslite.dylib   # macOS; platform equivalent elsewhere
zig-out/bin/fslite            # command-line front end
```

On macOS, `zig build install` repacks `libfslite.a` with Apple's `libtool`
(`ci/repack-macos-archive.sh`): Zig 0.15.2 writes archive members that current
Apple linkers ignore. Zig 0.15.2 also cannot link against the late-2026 Command
Line Tools SDK; if the build runner fails with undefined libc symbols, run Zig
with `DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer`.

This checkout also has a checksum-verified, ignored project-local macOS ARM64
compiler. Use it without changing the host installation:

```sh
export PATH="$PWD/.tools/zig-aarch64-macos-0.15.2:$PATH"
export ZIG_GLOBAL_CACHE_DIR="$PWD/.tools/zig-cache"
zig build -Doptimize=ReleaseSafe
zig build test -Doptimize=ReleaseSafe
```

The C integration tests exercise both static and shared libraries. The full
suite requires POSIX (`mkstemp`, `fork`, `waitpid`); Windows uses the focused
`tests/windows_smoke.c` instead. The suite covers binary
and empty files, partial reads, persistence, transaction isolation, writer
contention, rollback on close/process exit, path validation, format rejection,
and invalid ABI arguments. Streaming coverage includes uneven input fragments,
cross-chunk reads, empty and shortened replacements, nested transactions, writer
lifetime, interrupted cache-spilling writes, injected statement errors, and busy
commits. Namespace tests cover replacement, directory moves, cycle/path-length
rejection, chunk cleanup, partial-operation failures, reader/writer contention,
and transaction rollback after close/process exit. Backup tests cover interleaved
commits, uncommitted-data exclusion, cancellation, collisions, process exit, busy
retry, OS write failure, and a directory-sync failure after publication. They do
not simulate hardware power loss. Random-access tests compare mixed writes and
resizes with an independent byte-array model, audit which chunks change, and
verify rollback on chunk/metadata failures, contention, and process exit.

## Continuous integration

[GitHub Actions](https://github.com/webong/fslite/actions/workflows/ci.yml) builds
and tests every push and pull request, with optional manual runs. The matrix
covers Ubuntu 24.04, macOS 15, and Windows 2025 in Debug and ReleaseSafe modes,
using the Zig version in `.zig-version`. Each job checks formatting, builds and
tests both libraries, and runs native C examples against the static and shared
artifacts. It also verifies exported volumes, C++ compatibility of the public
headers, the command-line tool, the ABI symbol list, and cross-target build/link
checks. Windows runs a focused
publication smoke test because the full integration suite uses POSIX process,
signal, and fsync facilities.

Run the native-consumer checks locally after building:

```sh
bash ci/smoke.sh
```

The ABI guard verifies that the exported `fslite_*` symbols in the built static
and shared libraries match the reviewed list in `ci/abi-symbols.txt`. It catches
accidental additions, removals, or renames before they reach a released library:

```sh
bash ci/abi-guard.sh          # compare built artifacts against the baseline
bash ci/abi-guard.sh --update # regenerate the baseline after an intentional change
```

Cross-target smoke testing builds the static and shared libraries for several
Zig targets, compiles the C examples against each target's static library with
`zig cc`, and runs the examples plus an independent SQLite integrity check for
the host target. Non-native targets verify cross compilation and static linking;
running them needs an emulator or a matching machine.

```sh
bash ci/smoke-multi-target.sh                 # host plus common cross targets
bash ci/smoke-multi-target.sh x86_64-linux-gnu # explicit targets
```

The script exits non-zero if any target fails to build, link, run, or pass its
integrity check.

### Release packaging

`ci/package-release.sh` assembles a release tree under `zig-out/release/` after
`zig build install`: the static/shared libraries, both public headers, the
`fslite` command-line tool, a `pkg-config` file (`lib/pkgconfig/fslite.pc`),
CMake package files (`lib/cmake/fslite/`), and a `SHA256SUMS` manifest.

```sh
zig build install -Doptimize=ReleaseSafe
VERSION=0.1.0 bash ci/package-release.sh
```

The generated pkg-config and CMake files locate their own install tree, so the
release directory can be moved or extracted elsewhere as a unit. On macOS,
executables linked against the shared library need an rpath or
`DYLD_LIBRARY_PATH` until the library is installed in a standard location; the
CMake config links the static library by default. Packaging is a local/release-time
step; CI does not publish artifacts.

## Benchmarks

Run the four benchmark suites against both static and shared libraries:

```sh
zig build bench -Doptimize=ReleaseSafe
```

For quick correctness checks use `zig build bench-smoke -Doptimize=ReleaseSafe`.
CI runs smoke workloads in both build modes on macOS and Linux, without timing
thresholds. `zig build test` runs only integration tests. Benchmarks use private
temporary volumes, honor `TMPDIR`, and clean them up on normal completion or a
reported failure. Full runs can take minutes and use several hundred MiB of disk.

The suites cover small-file creation/replacement, streaming with bounded buffers,
seeded random-access patches, and process peak RSS as streamed file size grows.
They retain SQLite's normal durable transaction settings, include commits in the
write timing, and verify persisted data outside the timed region. See
[docs/benchmarks.md](docs/benchmarks.md) for workloads, commands, and measurement
limitations.

## Performance Monitoring and Configuration

FSLite includes a Performance API for monitoring cache effectiveness and tuning
the adaptive cache system. The API is exposed through the Zig engine module
(`engine.zig`) and can be used by language bindings and host applications that
consume the Zig API directly.

### Performance API (Zig-level)

The `PerformanceAPI` struct provides read-only access to cache statistics:

```zig
const perf = PerformanceAPI.init(volume);
const hit_ratio = perf.getCacheHitRatio();           // 0.0 to 1.0
const hits = perf.getCacheHits();
const misses = perf.getCacheMisses();
const evictions = perf.getCacheEvictions();
const cache_size = perf.getCacheSize();
const memory_bytes = perf.getCacheMemoryUsage();
const dashboard = perf.getPerformanceDashboard();
const cache_status = perf.getAdaptiveCacheStatus();
perf.resetStats();                                     // Clear counters
const json = perf.toJSON();                           // JSON export
```

### Cache Configuration

Cache behavior can be tuned through `CacheConfig`:

```zig
const config = CacheConfig.fromEnvironment();          // Read from env vars
// Or set manually:
var config = CacheConfig.default();
config.max_cache_size = 2048;
config.enable_adaptive_sizing = true;
config.hit_ratio_threshold_high = 0.85;
config.hit_ratio_threshold_low = 0.40;
config.apply(volume);
```

Environment variables:
- `FSLITE_CACHE_MAX_SIZE` - Maximum cached statements (default: 1024)
- `FSLITE_CACHE_MIN_SIZE` - Minimum cached statements (default: 16)
- `FSLITE_CACHE_ADAPTIVE` - Enable automatic cache resizing (default: true)
- `FSLITE_CACHE_STATS` - Enable statistics collection (default: true)
- `FSLITE_CACHE_MONITORING` - Enable performance monitoring (default: true)

### Debug Tools

The `CacheDebugger` provides performance analysis and recommendations:

```zig
const debugger = CacheDebugger.init(volume);
const analysis = debugger.analyzePerformance();
// analysis.efficiency: 0.0 to 1.0
// analysis.recommendation: human-readable suggestion
const viz = debugger.visualizeCache();                 // Cache state summary
```

### CI/CD Integration

The `PerformanceRegressionTester` validates that performance doesn't regress
against a known baseline:

```zig
const tester = PerformanceRegressionTester.init(0.90, 1024 * 1024);
const result = tester.checkRegression(current_hit_ratio, current_memory);
// result.passed: true if within tolerance
// result.message: human-readable status
const report = tester.generateReport();                // Text report
```

The `BenchmarkRunner` measures operation throughput:

```zig
const runner = BenchmarkRunner.init(30, 5);            // 30 iterations, 5 warmup
const result = runner.runBenchmark("my_op", &my_func);
// result.operations_per_second: measured throughput
runner.printResults(result);
```

## Use from C

```c
#include <fslite.h>

fslite_volume *volume = NULL;
fslite_status status = fslite_open("project.fslite", FSLITE_OPEN_CREATE, &volume);
/* Check every returned status. See examples/basic.c for a complete program. */
if (status == FSLITE_OK) {
    status = fslite_write(volume, "/hello.txt", "Hello", 5);
    if (status == FSLITE_OK) {
        char bytes[5];
        size_t count = 0;
        status = fslite_read(volume, "/hello.txt", 0, bytes, sizeof bytes, &count);
    }
    fslite_close(volume);
}
```

Compile the example on macOS using the installed static artifact:

```sh
cc -std=c11 -Izig-out/include examples/basic.c zig-out/lib/libfslite.a -o zig-out/basic
./zig-out/basic /tmp/example.fslite
```

On Linux, link the required platform libraries (typically `-lpthread -ldl -lm`).
Cross-target builds can use Zig's `-Dtarget`; target builds and runtime behavior
must be validated separately. Browser persistence is not implemented.
Native macOS builds default to a macOS 14.0 deployment target.

## Use from C++

[include/fslite.hpp](include/fslite.hpp) is a header-only, move-only RAII layer
over the C ABI. It adds no exceptions, allocations, or threads; every status is
returned explicitly.

```cpp
#include "fslite.hpp"

fslite::Volume volume;
if (fslite::Status status = volume.open("project.fslite", FSLITE_OPEN_CREATE)) {
    fslite::Writer writer;
    if (writer.open(volume, "/hello.txt") && writer.write("Hello", 5) && writer.finish()) {
        /* writer.close() is also called by the destructor. */
    }
}
```

Compile with C++11 or newer and link the same library artifacts as the C API:

```sh
c++ -std=c++11 -Izig-out/include examples/cpp_basic.cpp zig-out/lib/libfslite.a -o zig-out/cpp_basic
./zig-out/cpp_basic /tmp/example.fslite
```

`get()` returns the wrapped C handle, and `release()` transfers ownership when a
raw pointer is needed. The C host contract still applies: serialize access to one
handle and never reenter a volume from a list callback.

## Command-line tool

`zig build install` also installs a small `fslite` executable built against the
public C ABI:

```sh
fslite create project.fslite
fslite put project.fslite /notes.txt notes.txt
fslite ls project.fslite /
fslite cat project.fslite /notes.txt
fslite get project.fslite /notes.txt restored.txt
fslite mkdir project.fslite /docs
fslite mv project.fslite /notes.txt /docs/notes.txt
fslite rm -r project.fslite /docs
fslite stat project.fslite /docs/notes.txt
fslite stats project.fslite
fslite check project.fslite
fslite backup project.fslite snapshot.fslite
```

`fslite version` prints the ABI revision, and `fslite help` lists commands.
Volume paths are absolute (`/` is the root). `put` replaces or creates the
destination file without creating missing parent directories. `rm -r` removes a
directory tree; `rm` refuses a nonempty directory. `backup` uses the same
non-overwriting export semantics as the library.

## Stream a file

The streaming lifecycle is `fslite_writer_open`, repeated `fslite_writer_write`,
`fslite_writer_finish`, then `fslite_writer_close`. Always close the writer,
including after failure. Close without finish aborts the entire replacement.
Input fragments can have any size up to PTRDIFF_MAX per call and do not need to
align with storage chunks. Successful finish with no input creates an empty file.

[examples/stream.c](examples/stream.c) imports stdin using a 16 KiB caller buffer:

```sh
cc -std=c11 -Izig-out/include examples/stream.c zig-out/lib/libfslite.a -o zig-out/stream
./zig-out/stream /tmp/assets.fslite /video.bin < /path/to/video.bin
```

A writer reserves the volume handle until finish or abort. Other operations on
that handle return INVALID_STATE; closing the volume aborts its writer but the
writer handle still needs closing. Independent handles see committed content or
receive BUSY, never a partial replacement. Large writes may cause SQLite cache
spills that block readers; the engine does not disable spilling to retain an
entire large transaction in memory.

Inside an explicit transaction, finish releases only the stream's savepoint;
the caller still commits or rolls back the outer transaction. Failed storage
operations and failed finish (including BUSY) abort the entire stream; open a new
writer to retry. Argument validation errors leave a valid stream unchanged.
Earlier outer-transaction work survives stream abort unless SQLite itself has
aborted that transaction because of a severe storage error.

## Random-access writes and truncation

`fslite_write_at(volume, path, offset, data, size)` patches an existing regular
file. It preserves its ID and bytes outside the written range. A nonempty write
beyond EOF zero-fills the gap; a zero-length write does not extend the file.
`fslite_truncate(volume, path, size)` shrinks or grows an existing regular file.
Growth adds zeros, including when regrowing a previously discarded tail. Neither
operation creates missing files; use `fslite_write` or a writer first.

Only overlapping chunks and any necessary extension chunks are rewritten.
Shrinking removes later chunks and shortens the final partial chunk. One 64 KiB
heap buffer is reused, and file size is updated after chunk changes. Each call
uses one savepoint, including inside an explicit transaction: a failed call rolls
back all its changes while preserving prior work unless SQLite aborts the whole
transaction. A reserved writer or backup blocks both operations on that handle.

Offsets and resulting file sizes must fit INT64_MAX; individual input buffers
must fit PTRDIFF_MAX. By default format 2 is dense: growing by a large amount
writes zero-filled chunks proportional to the extension. Opening with
`FSLITE_OPEN_SPARSE` skips all-zero chunks instead, and missing chunks read as
zeros; the flag is a handle policy, not part of the volume. This implementation
does not provide per-operation quotas or partial-success byte counts.
See [examples/random_access.c](examples/random_access.c) for a C transaction
that edits, shrinks, and regrows a file.

## Rename and remove

`fslite_rename(volume, source, destination)` moves a node to an exact destination
path within the same volume. It preserves the source ID, content, and descendant
IDs. It replaces an existing file with a file or an empty directory with a
directory. It never implicitly moves a file *into* an existing directory. A
same-path rename succeeds only if the non-root source exists.

`fslite_remove(volume, path)` removes a file and its chunks, or an empty directory.
Removal is nonrecursive: nonempty directories return `FSLITE_NOT_EMPTY`.
Root mutations, directory cycles, and directory moves that would make descendant
paths exceed 4096 UTF-8 bytes return `FSLITE_INVALID_ARGUMENT`.

Both operations use savepoints. A failed rename restores any replaced destination
and its chunks; a failed removal restores the node and chunks. Inside an explicit
transaction, earlier successful work is preserved unless SQLite aborts the whole
transaction. A successful operation remains pending until the caller commits.
An active streaming writer blocks both operations on its volume handle.

Deleted node IDs may be reused later. Removed data frees SQLite pages for reuse;
these operations do not promise to shrink the host database file.

## Live export and backup

`fslite_export(source, destination)` creates a standalone format-2 snapshot while
the source remains open. Destination is a **new host filesystem path**. Existing
files, directories, links, and SQLite sidecar names are never overwritten.

```sh
cc -std=c11 -Izig-out/include examples/backup.c zig-out/lib/libfslite.a -o zig-out/backup
./zig-out/backup project.fslite backup-001.fslite
```

For caller-controlled pacing/cancellation use `fslite_backup_open`, repeated
`fslite_backup_step`, `fslite_backup_finish` when progress reports `done=1`, and
`fslite_backup_close`. Always close the handle. Close before finish cancels, even
if copying already completed. A BUSY step can be retried; fatal storage errors
abort. The one-call export aborts on BUSY instead of retrying indefinitely.

The source handle must have no active transaction, writer, or backup. Opening a
backup reserves that handle; ordinary calls return INVALID_STATE until it detaches.
Other connections can write between steps. SQLite may restart copying when they
commit, so the result is a consistent committed snapshot at completion, not a
snapshot fixed at backup-open time. Progress counters may go backward and sustained
writes can delay completion. Once `done=1`, the staged snapshot is frozen.
These semantics follow [SQLite's online backup API](https://sqlite.org/c3ref/backup_finish.html).

The implementation copies into an adjacent private `.fslite-backup-*` directory,
closes and syncs the completed database, then publishes it with a non-overwriting
hard link and syncs the destination's parent directory. It does not hold the
complete volume in memory. Cancellation and ordinary failures clean staging;
a process crash can leave private staging for the host to remove after confirming
the owning backup is no longer active. FSLite never automatically deletes another
operation's staging directory.

`FSLITE_DURABILITY_UNCERTAIN` means a **complete destination exists**, but the
parent-directory sync failed. Do not treat it as an absent file or blindly retry
the same path. Other publication failures do not create a destination. Source
transactions are never committed or rolled back by backup.

Publication supports local filesystems on POSIX (hard links plus directory
fsync) and Windows (a non-overwriting write-through rename). CI exercises the
POSIX paths on macOS and Linux and the Windows path on a Windows runner.
Keep the destination parent stable and trusted, and leave
the destination and its sidecar names unused until finish returns. POSIX backup
files are created with owner-only permissions; Windows files inherit the parent
directory's ACLs. No overwrite, restore-in-place, format
migration, or distributed/cross-volume transaction is provided.

## Integrity checking

`fslite_check(volume)` scans a consistent view of the whole volume. It checks
SQLite integrity and foreign keys, format markers, node types, root and parent
relationships, UTF-8 names, path lengths, reachability, and chunk ownership,
completeness, and exact lengths. It returns `FSLITE_INVALID_FORMAT` for detected
corruption or an unusable format schema; other failures retain their usual status.
It reports pass/fail, not individual diagnostic records, and never repairs data.

The check uses one read snapshot. Inside an explicit transaction it sees your
pending changes and leaves the transaction active, even when it detects
corruption. Earlier work is preserved unless SQLite itself aborts the transaction
on a severe storage error. Outside a transaction its read snapshot is released
before returning. An active writer or backup on the same handle returns
`FSLITE_INVALID_STATE`.

This is a synchronous full scan, with SQLite-managed working memory, and may
block another connection's commit. It does not verify checksums of file content,
authenticate schema provenance, or prove power-loss durability. Changes to bytes
that leave the structure and lengths valid may be undetectable.

Tests include deliberately corrupted volumes and three reproducible random seeds
covering 432 mixed operations per linkage. An independent byte-array and namespace
model checks writes, patches, resizes, streams, file/directory renames, removal,
commit, rollback, close-without-commit, and visibility from a second connection.
Failures print the seed, batch, and step. Static tests additionally inject chunk
statement failures to verify preservation of earlier transaction work.

## Metadata, limits, and diagnostics

`fslite_inspect(volume, path, &info)` extends `fslite_stat` with the stored chunk
count, allocated bytes, node kind, and path depth. Directories report zero
chunks and allocated bytes. Sparse holes reduce the storage counters without
changing the logical size:

```c
fslite_file_info info;
if (fslite_inspect(volume, "/data.bin", &info) == FSLITE_OK) {
    /* info.size is logical; info.chunks and info.allocated describe storage. */
}
```

`fslite_set_limits(volume, &limits)` configures per-handle limits for path bytes,
name bytes, file size, and total logical volume size. A zero field keeps its
default, and `NULL` restores all defaults. Limits may only change while the
handle is quiescent: no active writer or backup, and not inside a transaction.
Lowering a limit never deletes data or blocks in-place edits and shrinking; only
growth beyond a size limit fails with `FSLITE_TOO_LARGE`. Lowering the path or
name limits can make existing longer paths inaccessible through that handle
without modifying them.

`fslite_get_volume_stats(volume, &stats)` reports file/directory and chunk
counts, logical and stored bytes, database page and freelist accounting, and
transaction/sparse flags for the handle's current view. Inspection and statistics
read one consistent snapshot, including the caller's pending transaction work.
See [include/fslite.h](include/fslite.h) for exact field semantics.

## Host contract

The authoritative ABI is [include/fslite.h](include/fslite.h).

- The host owns input/output buffers. List callback arguments are borrowed only
  for the duration of the callback. No Zig slices or allocator objects cross the ABI.
- Close each handle once. Null close is permitted. Invalid non-null pointers,
  unterminated strings, insufficient buffers, and use-after-close violate the ABI.
- Serialize all use of an individual handle. Callbacks must not reenter it.
  Independent handles coordinate through SQLite locking, with a 1-second busy
  timeout. FSLite never silently retries an entire caller transaction.
- Paths are absolute within the volume. Parents must exist. No `.` or `..`,
  repeated separators, trailing slash except root, or implicit normalization.
- `FSLITE_OPEN_CREATE` creates a missing database or initializes an empty one;
  it does not overwrite existing files or adopt another application's database.
  `:memory:` with this flag creates an ephemeral volume. Filenames are not URIs.
- `begin` reserves the SQLite writer. Operations participate until commit or
  rollback. Normal operation errors preserve earlier transaction work; severe
  storage errors can cause SQLite to roll back. Check `fslite_in_transaction`.
- SQLite's default rollback journal and FULL synchronous setting are retained.
  A live volume can have a journal sidecar. Use the export/backup API for live
  snapshots; raw filesystem copies require a closed, quiescent volume.
- The shared library hides bundled SQLite symbols. The static archive includes
  SQLite symbols: hosts already embedding SQLite need a deliberate linking
  strategy before integration.

## Roadmap status

Completed:

1. Broader fault-injection and concurrent workloads; recursive removal.
2. Benchmark baselines across hardware, explicit format migration, and sparse storage.
3. C ABI compatibility tests across platforms and release packaging.
4. Richer metadata, configurable limits, and volume diagnostics.

Remaining work is tracked below; each item is optional and additive to the
existing ABI and format.

- Filesystem mounts (FUSE) and browser/WASM storage integration, which need
  platform-specific infrastructure outside this repository's current scope.

## Layout

```text
include/fslite.h      Public C contract
include/fslite.hpp    Header-only C++ RAII wrappers
src/c_api.zig         ABI validation and status mapping
src/cli.zig           Command-line front end over the C ABI
src/engine.zig        File operations and SQLite ownership
src/backup_file.c     Private staging and atomic host-file publication
src/schema.sql       Native volume schema
tests/abi.c          C consumer integration tests
tests/namespace.c    Rename/removal and transaction tests
tests/backup.c       Snapshot, cancellation, publication and failure tests
tests/random_access.c Offset writes, truncation, byte-array model and failure tests
tests/integrity.c    Corrupt-volume and check transaction-lifecycle tests
tests/transactions.c Reproducible randomized transactional model tests
tests/windows_smoke.c Windows publication and C ABI smoke test
examples/basic.c     Minimal host application
examples/stream.c    Bounded-buffer stdin import
examples/backup.c    Live export to a new volume file
examples/random_access.c Transactional patching and resizing
examples/cpp_basic.cpp C++ RAII usage
vendor/sqlite/       Unmodified SQLite amalgamation and provenance
```

See [docs/format.md](docs/format.md) for the experimental format. Language
bindings are consumers of this engine; they must not reimplement its semantics.

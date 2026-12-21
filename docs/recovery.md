# FSLite Disaster Recovery

This guide covers recovering FSLite volumes after corruption, data loss, or
other failures. FSLite volumes are SQLite databases, so standard SQLite
recovery techniques apply in addition to FSLite-specific procedures.

## Prerequisites

- `sqlite3` CLI tool (for direct database inspection)
- FSLite library and headers (for `fslite_check`, `fslite_export`)
- A recent backup (preferably created with `fslite_export`)

## Step 1: Verify the Volume

Before attempting recovery, determine the extent of the damage:

```sh
# Use FSLite's integrity checker
fslite check volume.fslite

# Or use SQLite's integrity check directly
sqlite3 volume.fslite "PRAGMA integrity_check;"
sqlite3 volume.fslite "PRAGMA foreign_key_check;"
```

If `fslite check` returns `FSLITE_OK`, the volume is internally consistent
and no recovery is needed. If it returns `FSLITE_INVALID_FORMAT`, the volume
has structural corruption.

## Step 2: Export a Consistent Snapshot

If the volume is readable but suspect, export it immediately. `fslite_export`
creates a new volume from a consistent committed snapshot:

```sh
fslite volume.fslite recovered.fslite
```

If export succeeds, the recovered volume is safe to use. Verify it:

```sh
fslite check recovered.fslite
fslite stats recovered.fslite
```

## Step 3: SQLite Recovery (if FSLite cannot open)

If `fslite_open` fails with `FSLITE_INVALID_FORMAT` but the file contains
SQLite data, try SQLite's built-in recovery:

```sh
# Recover as much as possible into a new database
sqlite3 volume.fslite ".recover" > recovered.sql
sqlite3 new_volume.fslite < recovered.sql

# Check integrity
sqlite3 new_volume.fslite "PRAGMA integrity_check;"
```

The recovered database will have the `nodes`, `chunks`, and `xattrs` tables
but may lack the `application_id` and `user_version` markers FSLite expects.
Restore them:

```sql
sqlite3 new_volume.fslite "PRAGMA application_id=0x46534c54;"
sqlite3 new_volume.fslite "PRAGMA user_version=2;"
```

Then try opening with FSLite:

```sh
fslite check new_volume.fslite
```

## Step 4: Backup-Based Recovery

If you have a backup created with `fslite_export`, use it directly:

```sh
# List available backups
ls -la backups/

# Use the most recent known-good backup
cp backups/volume-2024-01-15.fslite volume.fslite
fslite check volume.fslite
```

Backups created by `fslite_export` are self-contained, format-2 volumes.
They do not depend on the source volume.

## Step 5: Data Salvage from Corrupt Volume

If neither FSLite nor SQLite can open the volume, try salvaging individual
chunks from the raw SQLite file. This is a last resort:

```sh
# Dump chunk data as hex
sqlite3 volume.fslite "SELECT node_id, chunk_index, hex(data) FROM chunks;" > chunks.txt

# Reconstruct files from chunk data (application-specific)
```

This requires knowledge of the application's data format and is not automated
by FSLite.

## Prevention

The best recovery is prevention:

1. **Regular backups**: Use `fslite_export` on a schedule (cron, timer, etc.)
   to create consistent snapshots.

2. **Monitor volume health**: Run `fslite check` periodically to detect
   corruption early.

3. **Use transactions**: Group related operations in `fslite_begin`/
   `fslite_commit` so partial failures don't leave inconsistent state.

4. **Enable WAL mode**: FSLite uses DELETE journal mode for backup
   destinations but the primary volume uses the default journal mode.
   Consider the tradeoffs for your workload.

5. **Monitor disk space**: `fslite_set_limits` with `max_volume_bytes`
   prevents unexpected disk exhaustion.

## Recovery Decision Tree

```
Volume accessible?
├─ Yes ─┬─ fslite check passes? ─┬─ Yes ─> Use normally
│       │                        └─ No  ─> fslite export → verify → use export
│       └─ fslite check fails? ──┬─ Yes ─> SQLite .recover → fix pragmas → test
│       │                        └─ No  ─> Last-resort chunk salvage
└─ No  ─┬─ Have backup? ─┬─ Yes ─> Restore backup → verify
        │               └─ No  ─> SQLite .recover → fix pragmas → test
```

## Example: Complete Recovery Session

```sh
# 1. Detect problem
fslite check production.fslite
# → FSLITE_INVALID_FORMAT

# 2. Try FSLite export
fslite export production.fslite production-recovered.fslite
# → FSLITE_OK (export succeeded)

# 3. Verify recovered volume
fslite check production-recovered.fslite
# → FSLITE_OK

# 4. Use recovered volume
mv production-recovered.fslite production.fslite
```

## Related Documents

- [format.md](format.md) - Volume format specification
- [security.md](security.md) - Security considerations

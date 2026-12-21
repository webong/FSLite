# FSLite Security Considerations

## Threat Model

FSLite is an **embedded file engine** — it runs in the same process as the host
application. It does not provide:

- Process isolation (use separate processes or containers for that)
- Access control beyond what the host OS provides (file permissions apply to
  the volume file as a whole)
- Authentication or authorization
- Network security (FSLite has no network interface)
- Encryption at rest out of the box (see "Encryption" below)

The host application is responsible for validating all input before passing it
to FSLite. FSLite validates paths, sizes, and operation preconditions, but it
assumes the host is not malicious.

## File System Security

### Volume file permissions

The volume file is a regular file on the host filesystem. Protect it with
appropriate filesystem permissions:

```sh
chmod 600 data.fslite          # Owner read/write only
```

If multiple processes need access, use a shared group with `chmod 660` and
appropriate group membership. FSLite does not set permissions on the volume
file; it inherits the umask of the creating process.

### Volume directory

The directory containing the volume should also be protected, since an
attacker who can create, delete, or rename files in the directory could
replace the volume:

```sh
chmod 700 /path/to/volume/directory
```

## Encryption at Rest

FSLite does not include built-in encryption. To encrypt volume data at rest:

1. **Filesystem-level encryption**: Use the host OS filesystem encryption
   (e.g., FileVault on macOS, BitLocker on Windows, LUKS on Linux). This is
   the simplest and most robust approach.

2. **Custom SQLite VFS**: Register a custom `sqlite3_vfs` before calling
   `fslite_open`. FSLite calls `sqlite3_open_v2` which uses the default VFS;
   a custom VFS can encrypt/decrypt pages transparently:

   ```c
   sqlite3_vfs_register(&my_encrypted_vfs, 1);
   fslite_open("data.fslite", FSLITE_OPEN_CREATE, &vol);
   ```

   The host application is responsible for key management.

## Input Validation

FSLite validates all paths and rejects:

- Empty paths, relative paths, `.` and `..` components
- Trailing slashes (except root `/`)
- Repeated separators (`//`)
- Paths longer than 4096 UTF-8 bytes
- Names longer than 255 UTF-8 bytes
- NUL bytes in strings (C strings are NUL-terminated)

Host applications should also validate input before passing it to FSLite,
especially if the input comes from untrusted sources (network, user input,
etc.).

## Denial of Service

FSLite does not protect against denial-of-service attacks:

- A very large file can consume disk space and memory
- A deeply nested directory tree can consume stack and memory
- Concurrent writers can cause BUSY errors and contention

Host applications should enforce their own limits using `fslite_set_limits`:
- `max_file_size` — maximum size of any single file
- `max_volume_bytes` — total logical size of the volume
- `max_path_bytes` / `max_name_bytes` — path and name length limits

## SQLite Considerations

FSLite uses SQLite with:
- `PRAGMA foreign_keys=ON` — referential integrity enforced
- `PRAGMA trusted_schema=OFF` — no trusted schema execution
- `PRAGMA journal_mode=DELETE` for backup destinations
- `PRAGMA synchronous=FULL` for durable transactions
- 1-second busy timeout

The host application should not open the same volume file with a separate
SQLite connection unless it understands the locking implications. FSLite
holds the SQLite connection for the lifetime of the volume handle.

## Secure Deletion

Deleted data may remain in SQLite's freelist pages until the database file
is VACUUMed. If sensitive data must be unrecoverable:

1. Delete the data via FSLite (`fslite_remove` or `fslite_remove_recursive`)
2. Run `VACUUM` on the volume via a direct SQLite connection, or
3. Delete the entire volume file and recreate it

FSLite does not automatically VACUUM after deletions.

## No Secrets in Volume Metadata

FSLite does not store secrets in volume metadata. File names, sizes, and
timestamps are visible to anyone who can read the volume file. Encrypt the
volume file if file names or access patterns are sensitive.

## Dependencies

FSLite bundles SQLite 3.54.1 (vendored). Monitor SQLite security advisories
and upgrade the vendored copy when vulnerabilities are announced. The
`.zig-version` pins the Zig compiler; update it to receive compiler security
fixes.

## Reporting Security Issues

Security vulnerabilities should be reported privately to the project
maintainers, not filed as public issues. See the repository's security
policy for contact information.

# FSLite ABI Stability Policy

## Current State

FSLite is at **ABI revision 7** (see `fslite_abi_version()`). The on-disk
volume format is version 2. Both are experimental: compatibility across
releases is not yet promised.

## Versioning Scheme

FSLite follows semantic versioning with separate guarantees for the ABI and
the volume format:

| Component | Version | Stability | Policy |
|-----------|---------|-----------|--------|
| Library   | semver  | Experimental until 1.0.0 | Breaking changes allowed in 0.x |
| C ABI     | integer (rev 7) | Experimental until 1.0.0 | Symbols may change in 0.x |
| Format    | integer (v2) | Experimental | Format migrations provided |

## ABI Revision

`fslite_abi_version()` returns the current ABI revision. It increments when
the exported symbol set, function signatures, struct layouts, or status code
semantics change in a backward-incompatible way.

The reviewed symbol list lives in `ci/abi-symbols.txt` and is enforced by
`ci/abi-guard.sh` on every CI run. Any change to the symbol list requires
an ABI revision bump.

## Release Channels

- **0.x releases**: ABI and format may change between releases. Consumers
  should pin an exact version and re-test on upgrade.
- **1.0.0**: First release with ABI and format stability promises. After
  1.0.0:
  - Minor releases (0.1.x) add symbols only; never remove or change existing
    ones. ABI revision stays the same.
  - Major releases (1.x.0) may remove deprecated symbols and bump the ABI
    revision. Deprecated symbols remain for at least one major release.
- **Patch releases (x.y.z)** never change the ABI or format.

## Deprecation

Symbols scheduled for removal are marked `FSLITE_DEPRECATED` in
`include/fslite.h`. Deprecated symbols remain available for at least one
major release after deprecation. Use `fslite_abi_compatible()` to check at
runtime whether a consumer's expected ABI revision is supported.

## Runtime Compatibility Check

```c
uint32_t abi = fslite_abi_version();
if (abi < 7) {
    /* This binary was compiled against an older ABI. */
}
```

`fslite_abi_compatible(major, minor)` returns nonzero if the running
library's ABI is compatible with the given version. Compatibility means the
library implements every symbol and semantic the consumer expects.

## Volume Format

Format v2 is the current on-disk format. `fslite_migrate()` upgrades v1
volumes to v2 in place. Format changes require a new `fslite_migrate`
path and are announced in release notes.

## Changes to This Policy

Changes to this document require a proposal and maintainer approval. The
policy is versioned alongside the library it describes.

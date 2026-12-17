#!/bin/sh
# Repack a Zig-produced static archive with Apple's libtool.
#
# Zig 0.15.2 writes Mach-O archive members that are not 8-byte aligned and
# have mode 000. Current Apple linkers (Command Line Tools from late 2026)
# ignore such members, so `cc app.c libfslite.a` fails with undefined symbols.
# Re-archiving with `libtool -static` produces an archive both old and new
# Apple linkers accept. Invoked by build.zig for native macOS installs.
#
# Usage: repack-macos-archive.sh <input.a> <output.a>
set -eu
input=$1
output=$2
work=$(mktemp -d "${TMPDIR:-/tmp}/fslite-repack.XXXXXX")
trap 'rm -rf "$work"' EXIT
case "$input" in /*) ;; *) input="$PWD/$input" ;; esac
(
    cd "$work"
    ar x "$input"
    rm -f __.SYMDEF '__.SYMDEF SORTED'
    chmod 644 ./*.o
    libtool -static -no_warning_for_no_symbols -o repacked.a ./*.o
)
mv "$work/repacked.a" "$output"

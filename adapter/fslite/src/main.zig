// fslite adapter for Ext (ext.adapter/2.0 protocol, argv runtime).
//
// Invocation: fslite-adapter <operation> [selection] [args...]
//
// Operations:
//   list         - list available selections (volume paths)
//   validate     - validate a selection (volume path exists and opens)
//   run          - run an operation against a volume (write/read/etc.)
//   open         - open a volume session
//   doctor       - diagnose the adapter and volume

const std = @import("std");
const c = @cImport({
    @cInclude("fslite.h");
});

const chunk_size = 64 * 1024;

/// Convert a Zig string slice to a C NUL-terminated string pointer.
/// The caller must ensure the underlying memory is NUL-terminated
/// (string literals and argsAlloc results are).
fn cstr(s: []const u8) [*c]const u8 {
    return s.ptr;
}

fn fail(msg: []const u8) noreturn {
    std.debug.print("{s}\n", .{msg});
    std.process.exit(1);
}

fn print(comptime fmt: []const u8, args: anytype) !void {
    var buffer: [4096]u8 = undefined;
    const text = try std.fmt.bufPrint(&buffer, fmt, args);
    try std.fs.File.stdout().writeAll(text);
}

fn out(comptime fmt: []const u8, args: anytype) !void {
    try print(fmt, args);
}

fn openVolume(path: []const u8, flags: u32) ?*c.fslite_volume {
    var volume: ?*c.fslite_volume = null;
    const status = c.fslite_open(cstr(path), flags, &volume);
    if (status != c.FSLITE_OK) {
        std.debug.print("fslite_open({s}): {s}\n", .{
            path,
            std.mem.sliceTo(c.fslite_status_string(status), 0),
        });
        return null;
    }
    return volume;
}

fn operationList() !void {
    // List available selections: any readable volume path or the current directory.
    // We can't enumerate arbitrary paths, so we list common candidates.
    const candidates = [_][]const u8{ "/", "." };
    try out("available selections:\n", .{});
    for (candidates) |cand| {
        var volume: ?*c.fslite_volume = null;
        const status = c.fslite_open(cstr(cand), 0, &volume);
        if (status == c.FSLITE_OK) {
            try out("  {s} (openable)\n", .{cand});
            c.fslite_close(volume);
        } else {
            try out("  {s} (not openable: {s})\n", .{
                cand,
                std.mem.sliceTo(c.fslite_status_string(status), 0),
            });
        }
    }
}

fn operationValidate(selection: []const u8) !void {
    var volume: ?*c.fslite_volume = null;
    const status = c.fslite_open(cstr(selection), 0, &volume);
    if (status != c.FSLITE_OK) {
        try out("invalid volume {s}: {s}\n", .{
            selection,
            std.mem.sliceTo(c.fslite_status_string(status), 0),
        });
        std.process.exit(1);
    }
    try out("volume {s} is valid\n", .{selection});
    c.fslite_close(volume);
}

fn operationDoctor(selection: ?[]const u8) !void {
    try out("fslite adapter doctor\n", .{});
    try out("  ABI revision: {d}\n", .{c.fslite_abi_version()});
    if (selection) |sel| {
        var volume: ?*c.fslite_volume = null;
        const status = c.fslite_open(cstr(sel), 0, &volume);
        if (status != c.FSLITE_OK) {
            try out("  volume {s}: cannot open ({s})\n", .{
                sel,
                std.mem.sliceTo(c.fslite_status_string(status), 0),
            });
        } else {
            var stats: c.fslite_volume_stats = undefined;
            const stats_status = c.fslite_get_volume_stats(volume, &stats);
            if (stats_status == c.FSLITE_OK) {
                try out("  volume {s}: OK\n", .{sel});
                try out("    files: {d}, directories: {d}, chunks: {d}\n", .{
                    stats.file_count, stats.directory_count, stats.chunk_count,
                });
                try out("    logical_bytes: {d}, database_bytes: {d}\n", .{
                    stats.logical_bytes, stats.database_bytes,
                });
            } else {
                try out("  volume {s}: opened but stats failed ({s})\n", .{
                    sel,
                    std.mem.sliceTo(c.fslite_status_string(stats_status), 0),
                });
            }
            c.fslite_close(volume);
        }
    } else {
        try out("  no selection given; use 'fslite-adapter doctor <volume>'\n", .{});
    }
}

fn operationRun(selection: []const u8, args: [][:0]u8) !void {
    // Run an operation on a volume. First arg is the subcommand:
    //   write <path> <data>   - write/create a file
    //   read  <path>          - read and print a file
    //   stat  <path>          - show file metadata
    //   ls    [path]          - list directory (default /)
    //   check             - run integrity check
    if (args.len == 0) {
        try out("usage: fslite-adapter run <volume> <subcommand> [args...]\n", .{});
        try out("  subcommands: write <path> <data> | read <path> | stat <path> | ls [path] | check\n", .{});
        std.process.exit(2);
    }

    var volume: ?*c.fslite_volume = null;
    const open_status = c.fslite_open(cstr(selection), 0, &volume);
    if (open_status != c.FSLITE_OK) {
        try out("cannot open volume {s}: {s}\n", .{
            selection,
            std.mem.sliceTo(c.fslite_status_string(open_status), 0),
        });
        std.process.exit(1);
    }
    defer c.fslite_close(volume);

    const subcommand = args[0];
    if (std.mem.eql(u8, subcommand, "write")) {
        if (args.len < 3) {
            try out("usage: fslite-adapter run <volume> write <path> <data>\n", .{});
            std.process.exit(2);
        }
        const path = args[1];
        const data = args[2];
        const status = c.fslite_write(volume, cstr(path), data.ptr, data.len);
        if (status != c.FSLITE_OK) {
            try out("write failed: {s}\n", .{std.mem.sliceTo(c.fslite_status_string(status), 0)});
            std.process.exit(1);
        }
        try out("wrote {d} bytes to {s}\n", .{data.len, path});
    } else if (std.mem.eql(u8, subcommand, "read")) {
        if (args.len < 2) {
            try out("usage: fslite-adapter run <volume> read <path>\n", .{});
            std.process.exit(2);
        }
        const path = args[1];
        var buffer: [chunk_size]u8 = undefined;
        var offset: u64 = 0;
        while (true) {
            var count: usize = 0;
            const status = c.fslite_read(volume, cstr(path), offset, &buffer, buffer.len, &count);
            if (status != c.FSLITE_OK) {
                try out("read failed: {s}\n", .{std.mem.sliceTo(c.fslite_status_string(status), 0)});
                std.process.exit(1);
            }
            if (count == 0) break;
            try std.fs.File.stdout().writeAll(buffer[0..count]);
            offset += count;
        }
    } else if (std.mem.eql(u8, subcommand, "stat")) {
        if (args.len < 2) {
            try out("usage: fslite-adapter run <volume> stat <path>\n", .{});
            std.process.exit(2);
        }
        const path = args[1];
        var info: c.fslite_file_info = undefined;
        const status = c.fslite_inspect(volume, cstr(path), &info);
        if (status != c.FSLITE_OK) {
            try out("stat failed: {s}\n", .{std.mem.sliceTo(c.fslite_status_string(status), 0)});
            std.process.exit(1);
        }
        try out("path: {s}\n", .{path});
        try out("kind: {s}\n", .{if (info.kind == c.FSLITE_DIRECTORY) "directory" else "file"});
        try out("id: {d}\n", .{info.id});
        try out("size: {d}\n", .{info.size});
        try out("chunks: {d}\n", .{info.chunks});
        try out("allocated: {d}\n", .{info.allocated});
        try out("depth: {d}\n", .{info.depth});
    } else if (std.mem.eql(u8, subcommand, "ls")) {
        const list_path = if (args.len >= 2) args[1] else "/";
        var buffer: [1024]u8 = undefined;
        const cb = &listCallback;
        const status = c.fslite_list(volume, cstr(list_path), cb, &buffer);
        if (status != c.FSLITE_OK) {
            try out("list failed: {s}\n", .{std.mem.sliceTo(c.fslite_status_string(status), 0)});
            std.process.exit(1);
        }
    } else if (std.mem.eql(u8, subcommand, "check")) {
        const status = c.fslite_check(volume);
        if (status != c.FSLITE_OK) {
            try out("integrity check failed: {s}\n", .{std.mem.sliceTo(c.fslite_status_string(status), 0)});
            std.process.exit(1);
        }
        try out("integrity check: ok\n", .{});
    } else {
        try out("unknown subcommand: {s}\n", .{subcommand});
        std.process.exit(2);
    }
}

fn listCallback(_: ?*anyopaque, name: [*c]const u8, name_size: usize, info: [*c]const c.fslite_info) callconv(.c) i32 {
    const kind: []const u8 = if (info.*.kind == c.FSLITE_DIRECTORY) "d" else "-";
    const name_slice = name[0..name_size];
    std.debug.print("{s} {d:>12} {s}\n", .{kind, info.*.size, name_slice});
    return 0;
}

fn operationOpen(selection: []const u8) !void {
    // Open a volume and print a session handle for subsequent operations.
    var volume: ?*c.fslite_volume = null;
    const status = c.fslite_open(cstr(selection), 0, &volume);
    if (status != c.FSLITE_OK) {
        try out("cannot open volume {s}: {s}\n", .{
            selection,
            std.mem.sliceTo(c.fslite_status_string(status), 0),
        });
        std.process.exit(1);
    }
    try out("opened volume {s} (session ready)\n", .{selection});
    c.fslite_close(volume);
}

pub fn main() !void {
    const args = try std.process.argsAlloc(std.heap.page_allocator);

    if (args.len < 2) {
        std.debug.print("usage: fslite-adapter <operation> [selection] [args...]\n", .{});
        std.debug.print("operations: list | validate <volume> | run <volume> <subcommand> [args] | open <volume> | doctor [volume]\n", .{});
        std.process.exit(2);
    }

    const operation = args[1];

    if (std.mem.eql(u8, operation, "list")) {
        try operationList();
    } else if (std.mem.eql(u8, operation, "validate")) {
        if (args.len < 3) {
            std.debug.print("usage: fslite-adapter validate <volume>\n", .{});
            std.process.exit(2);
        }
        try operationValidate(args[2]);
    } else if (std.mem.eql(u8, operation, "doctor")) {
        const selection = if (args.len >= 3) args[2] else null;
        try operationDoctor(selection);
    } else if (std.mem.eql(u8, operation, "run")) {
        if (args.len < 3) {
            std.debug.print("usage: fslite-adapter run <volume> <subcommand> [args...]\n", .{});
            std.process.exit(2);
        }
        try operationRun(args[2], args[3..]);
    } else if (std.mem.eql(u8, operation, "open")) {
        if (args.len < 3) {
            std.debug.print("usage: fslite-adapter open <volume>\n", .{});
            std.process.exit(2);
        }
        try operationOpen(args[2]);
    } else {
        std.debug.print("unknown operation: {s}\n", .{operation});
        std.process.exit(2);
    }
}

const std = @import("std");
const builtin = @import("builtin");

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});

    // Paths to the FSLite install tree (built by `zig build install` in the parent repo).
    const fslite_root = "/Users/webong/Documents/ChatGPT/Null Void/fslite/zig-out";
    const fslite_include = @as(std.Build.LazyPath, .{ .cwd_relative = fslite_root ++ "/include" });
    const fslite_lib_file = @as(std.Build.LazyPath, .{ .cwd_relative = fslite_root ++ "/lib/libfslite.a" });

    const module = b.createModule(.{
        .root_source_file = b.path("src/main.zig"),
        .target = target,
        .optimize = optimize,
        .link_libc = true,
    });
    module.addIncludePath(fslite_include);
    std.Build.Module.addObjectFile(module, fslite_lib_file);

    // Platform libraries needed by the static archive on Linux.
    if (target.result.os.tag == .linux) {
        std.Build.Module.linkSystemLibrary(module, "pthread", .{});
        std.Build.Module.linkSystemLibrary(module, "dl", .{});
        std.Build.Module.linkSystemLibrary(module, "m", .{});
    }

    const exe = b.addExecutable(.{
        .name = "fslite-adapter",
        .root_module = module,
    });

    b.installArtifact(exe);

    const run_cmd = b.addRunArtifact(exe);
    run_cmd.step.dependOn(b.getInstallStep());
}

// SPDX-License-Identifier: GPL-3.0-or-later
const std = @import("std");

// Verify the embedded filesystem before passing any of it to the reader.
export fn payload_matches(bytes: [*]const u8, size: usize, expected: *const [32]u8) bool {
    var actual: [32]u8 = undefined;
    std.crypto.hash.sha2.Sha256.hash(bytes[0..size], &actual, .{});
    return std.mem.eql(u8, &actual, expected);
}

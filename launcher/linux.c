// SPDX-License-Identifier: GPL-3.0-or-later
// Type 2 AppImage entry point. Read only our own verified SquashFS image.
// No mount, privileged helper, external extractor or shared unpack directory.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "squashfuse.h"
#include "payload.h"

extern bool payload_matches(const unsigned char *, size_t, const unsigned char *);
static volatile sig_atomic_t child;

static void forward(int sig) {
    if (child > 0) kill(child, sig);
}

static int discard(const char *path, const struct stat *st, int type, struct FTW *info) {
    (void)st; (void)type; (void)info;
    return remove(path);
}

static bool safe_name(const char *name) {
    return name && name[0] && !strchr(name, '/') && strcmp(name, ".") && strcmp(name, "..");
}

static bool extract_entry(sqfs *fs, sqfs_traverse *walk) {
    sqfs_inode inode;
    const char *path = walk->path;
    if (!safe_name(sqfs_dentry_name(&walk->entry)) ||
        sqfs_inode_get(fs, &inode, walk->entry.inode)) return false;
    if (S_ISDIR(inode.base.mode)) return mkdir(path, 0700) == 0;
    if (S_ISLNK(inode.base.mode)) {
        // The icon and interpreter aliases all point to siblings.
        char target[NAME_MAX+1];
        size_t size = sizeof target;
        return inode.xtra.symlink_size < size && !sqfs_readlink(fs, &inode, target, &size)
            && safe_name(target) && symlink(target, path) == 0;
    }
    if (!S_ISREG(inode.base.mode)) return false;
    FILE *output = fopen(path, "wbx");
    if (!output) return false;
    uint64_t pos = 0;
    while (pos < inode.xtra.reg.file_size) {
        char block[65536];
        sqfs_off_t count = sizeof block;
        if (sqfs_read_range(fs, &inode, pos, &count, block) || count <= 0 ||
            count > (sqfs_off_t)sizeof block || fwrite(block, 1, count, output) != (size_t)count) break;
        pos += count;
    }
    return fclose(output) == 0 && pos == inode.xtra.reg.file_size &&
        chmod(path, (inode.base.mode & 0111) ? 0700 : 0600) == 0;
}

static bool unpack(int fd, off_t offset) {
    sqfs fs;
    if (sqfs_init(&fs, fd, offset)) return false;
    sqfs_traverse walk;
    sqfs_err err = sqfs_traverse_open(&walk, &fs, sqfs_inode_root(&fs));
    if (!err) {
        while (sqfs_traverse_next(&walk, &err)) {
            if (!walk.dir_end && !extract_entry(&fs, &walk)) {
                err = SQFS_ERR;
                break;
            }
        }
        sqfs_traverse_close(&walk);
    }
    sqfs_destroy(&fs);
    return !err && access("AppRun", X_OK) == 0;
}

static int run(char *dir, char **args) {
    char app[PATH_MAX], image[PATH_MAX], cwd[PATH_MAX];
    if (!realpath("/proc/self/exe", image) || !getcwd(cwd, sizeof cwd)
        || snprintf(app, sizeof app, "%s/AppRun", dir) >= (int)sizeof app
        || setenv("APPIMAGE", image, 1) || setenv("APPDIR", dir, 1)
        || setenv("OWD", cwd, 1) || setenv("ARGV0", args[0], 1)) return 1;
    if (args[1] && !strcmp(args[1], "--appimage-extract-and-run")) args++;
    args[0] = app;
    pid_t pid = fork();
    if (pid < 0) return 1;
    if (!pid) {
        execv(app, args);
        perror("Cannot start AppRun");
        _exit(1);
    }
    child = pid;
    signal(SIGINT, forward);
    signal(SIGTERM, forward);
    signal(SIGHUP, forward);
    int status;
    pid_t result;
    do result = waitpid(pid, &status, 0); while (result < 0 && errno == EINTR);
    child = 0;
    return result == pid && WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

int main(int argc, char **argv) {
    const char *option = argc > 1 ? argv[1] : "";
    int fd = open("/proc/self/exe", O_RDONLY | O_CLOEXEC);
    struct stat st;
    if (fd < 0 || fstat(fd, &st) || st.st_size <= PAYLOAD_SIZE) return 1;
    off_t offset = st.st_size - PAYLOAD_SIZE;
    if (!strcmp(option, "--appimage-offset")) {
        printf("%lld\n", (long long)offset);
        return 0;
    }
    if (!strcmp(option, "--appimage-version")) {
        puts("SecretRecomp Type 2 extract-and-run");
        return 0;
    }
    bool extract = !strcmp(option, "--appimage-extract");
    if ((extract && argc != 2) || (!strncmp(option, "--appimage-", 11)
        && !extract && strcmp(option, "--appimage-extract-and-run"))) {
        fputs("Supported options: --appimage-extract, --appimage-extract-and-run, "
              "--appimage-offset, --appimage-version\n", stderr);
        return !strcmp(option, "--appimage-help") ? 0 : 1;
    }
    unsigned char *image = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (image == MAP_FAILED || !payload_matches(image + offset, PAYLOAD_SIZE, payload_digest)) {
        fputs("Damaged AppImage payload. Verify your download.\n", stderr);
        return 1;
    }
    munmap(image, st.st_size);
    int cwd = open(".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (cwd < 0) return 1;
    char dir[PATH_MAX];
    if (extract) {
        strcpy(dir, "squashfs-root");
        if (mkdir(dir, 0700)) {
            perror("Cannot create a new squashfs-root directory");
            return 1;
        }
    } else {
        const char *tmp = getenv("TMPDIR");
        if (!tmp || *tmp != '/') tmp = "/tmp";
        if (snprintf(dir, sizeof dir, "%s/SecretRecomp-XXXXXX", tmp) >= (int)sizeof dir ||
            !mkdtemp(dir)) {
            fputs("Cannot create a temporary launcher directory.\n", stderr);
            return 1;
        }
    }
    bool ready = chdir(dir) == 0 && unpack(fd, offset);
    close(fd);
    if (fchdir(cwd)) return 1;
    close(cwd);
    if (ready && extract) return 0;
    if (!ready) fputs("Failed to unpack launcher. Check available space.\n", stderr);
    int result = ready ? run(dir, argv) : 1;
    if (nftw(dir, discard, 16, FTW_DEPTH | FTW_PHYS)) perror("Temporary directory cleanup");
    return result;
}

#define _POSIX_C_SOURCE 200809L

#include "dir_manager.h"
#include <dirent.h>
#include <errno.h>
#include <inttypes.h>
#include <sys/types.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct {
    char **items;
    size_t count;
    size_t capacity;
} NameList;

static void report_error(const char *operation, const char *path)
{
    int error = errno;
    fprintf(stderr, "%s: %s: %s\n",
            operation, path, strerror(error));
}

static void free_names(NameList *list)
{
    for (size_t i = 0; i < list->count; i++)
        free(list->items[i]);

    free(list->items);
}

/* Copy each entry before readdir reuses its storage. */
static int add_name(NameList *list, const char *name)
{
    if (list->count == list->capacity) {
        if (list->capacity > SIZE_MAX / 2 / sizeof(*list->items)) {
            errno = EOVERFLOW;
            return -1;
        }

        size_t new_capacity =
            list->capacity == 0 ? 16 : list->capacity * 2;

        char **new_items = realloc(
            list->items,
            new_capacity * sizeof(*new_items)
        );

        if (new_items == NULL)
            return -1;

        list->items = new_items;
        list->capacity = new_capacity;
    }

    char *copy = strdup(name);

    if (copy == NULL)
        return -1;

    list->items[list->count++] = copy;

    return 0;
}

static char *join_path(const char *directory, const char *name)
{
    size_t dir_len = strlen(directory);
    size_t name_len = strlen(name);

    if (dir_len > SIZE_MAX - 2 ||
        name_len > SIZE_MAX - dir_len - 2) {
        errno = EOVERFLOW;
        return NULL;
    }

    char *path = malloc(dir_len + name_len + 2);

    if (path == NULL)
        return NULL;

    const char *separator =
        dir_len > 0 && directory[dir_len - 1] == '/'
        ? "" : "/";

    snprintf(path, dir_len + name_len + 2,
             "%s%s%s", directory, separator, name);

    return path;
}

/* Sort names in ascending bytewise lexicographic order. */
static int compare_names(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static const char *file_suffix(mode_t mode)
{
    if (S_ISDIR(mode))
        return "/";

    if (S_ISLNK(mode))
        return "@";

    if (S_ISREG(mode) &&
        (mode & (S_IXUSR | S_IXGRP | S_IXOTH)))
        return "*";

    return "";
}

static int run_myls(int argc, char **argv)
{
    if ((argc != 2 && argc != 3) ||
        strcmp(argv[1], "-F") != 0) {
        fprintf(stderr, "Usage: myls -F [directory]\n");
        return 1;
    }

    const char *directory = argc == 3 ? argv[2] : ".";

    DIR *stream = opendir(directory);

    if (stream == NULL) {
        report_error("myls: opendir", directory);
        return 1;
    }

    NameList names = {0};
    int status = 0;

    for (;;) {
        errno = 0;

        struct dirent *entry = readdir(stream);

        if (entry == NULL) {
            if (errno != 0) {
                report_error("myls: readdir", directory);
                status = 1;
            }
            break;
        }

        /* Match normal ls behavior by skipping hidden entries. */
        if (entry->d_name[0] == '.')
            continue;

        if (add_name(&names, entry->d_name) != 0) {
            report_error("myls: allocation", directory);
            status = 1;
            break;
        }
    }

    if (closedir(stream) == -1) {
        report_error("myls: closedir", directory);
        status = 1;
    }

    if (status == 0) {
        if (names.count > 1) {
            qsort(names.items, names.count,
                  sizeof(*names.items), compare_names);
        }

        for (size_t i = 0; i < names.count; i++) {
            char *path = join_path(directory, names.items[i]);

            if (path == NULL) {
                report_error("myls: allocation", directory);
                status = 1;
                break;
            }

            struct stat info;

            if (lstat(path, &info) == -1) {
                report_error("myls: lstat", path);
                status = 1;
            } else if (printf("%s%s\n", names.items[i],
                              file_suffix(info.st_mode)) < 0) {
                report_error("myls: output", directory);
                status = 1;
                free(path);
                break;
            }

            free(path);
        }
    }

    free_names(&names);

    if (fflush(stdout) == EOF) {
        report_error("myls: output", directory);
        status = 1;
    }

    return status;
}

typedef struct {
    dev_t device;
    ino_t inode;
} InodeKey;

typedef struct {
    InodeKey *items;
    size_t count;
    size_t capacity;
} InodeList;

typedef struct {
    InodeList files;
    InodeList directories;
    uintmax_t total;
    size_t file_count;
    size_t directory_count;
    size_t errors;
    int no_dedup;
} DuState;

/* Return 1 for a new inode, 0 for a known inode, -1 on failure. */
static int remember_inode(InodeList *list, const struct stat *info)
{
    for (size_t i = 0; i < list->count; i++) {
        if (list->items[i].device == info->st_dev &&
            list->items[i].inode == info->st_ino)
            return 0;
    }

    if (list->count == list->capacity) {
        if (list->capacity > SIZE_MAX / 2 / sizeof(*list->items)) {
            errno = EOVERFLOW;
            return -1;
        }

        size_t capacity = list->capacity == 0
                          ? 16 : list->capacity * 2;

        InodeKey *items = realloc(
            list->items, capacity * sizeof(*items)
        );

        if (items == NULL)
            return -1;

        list->items = items;
        list->capacity = capacity;
    }

    list->items[list->count++] =
        (InodeKey){info->st_dev, info->st_ino};

    return 1;
}

static void du_error(DuState *state,
                     const char *operation,
                     const char *path)
{
    report_error(operation, path);
    state->errors++;
}

static int count_file(DuState *state,
                      const struct stat *info,
                      const char *path)
{
    state->file_count++;

    if (!state->no_dedup) {
        int result = remember_inode(&state->files, info);

        if (result < 0) {
            du_error(state, "mydu: inode allocation", path);
            return -1;
        }

        if (result == 0)
            return 0;
    }

    if (info->st_size < 0 ||
        (uintmax_t)info->st_size > UINTMAX_MAX - state->total) {
        errno = EOVERFLOW;
        du_error(state, "mydu: size overflow", path);
        return -1;
    }

    state->total += (uintmax_t)info->st_size;

    return 0;
}

static int scan_directory(const char *directory, DuState *state)
{
    struct stat info;

    if (lstat(directory, &info) == -1) {
        du_error(state, "mydu: lstat", directory);
        return 0;
    }

    if (!S_ISDIR(info.st_mode)) {
        errno = ENOTDIR;
        du_error(state, "mydu: directory required", directory);
        return 0;
    }

    /* Directory tracking remains active in both modes. */
    for (size_t i = 0; i < state->directories.count; i++) {
        if (state->directories.items[i].device == info.st_dev &&
            state->directories.items[i].inode == info.st_ino)
            return 0;
    }

    DIR *stream = opendir(directory);

    if (stream == NULL) {
        du_error(state, "mydu: opendir", directory);
        return 0;
    }

    NameList children = {0};
    int fatal = 0;

    if (remember_inode(&state->directories, &info) < 0) {
        du_error(state, "mydu: inode allocation", directory);
        fatal = 1;
    } else {
        state->directory_count++;
    }

    while (!fatal) {
        errno = 0;

        struct dirent *entry = readdir(stream);

        if (entry == NULL) {
            if (errno != 0)
                du_error(state, "mydu: readdir", directory);

            break;
        }

        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0)
            continue;

        char *path = join_path(directory, entry->d_name);

        if (path == NULL) {
            du_error(state, "mydu: path allocation", directory);
            fatal = 1;
            break;
        }

        if (lstat(path, &info) == -1) {
            du_error(state, "mydu: lstat", path);
        } else if (S_ISREG(info.st_mode)) {
            if (count_file(state, &info, path) < 0)
                fatal = 1;
        } else if (S_ISDIR(info.st_mode)) {
            if (add_name(&children, path) < 0) {
                du_error(state, "mydu: path allocation", path);
                fatal = 1;
            }
        }

        /* Symbolic links and special files are ignored. */
        free(path);
    }

    /* Close the current stream before recursive descent. */
    if (closedir(stream) == -1) {
        du_error(state, "mydu: closedir", directory);
        fatal = 1;
    }

    for (size_t i = 0; !fatal && i < children.count; i++) {
        if (scan_directory(children.items[i], state) < 0)
            fatal = 1;
    }

    free_names(&children);

    return fatal ? -1 : 0;
}

static int run_mydu(int argc, char **argv)
{
    DuState state = {0};

    const char *directory = ".";
    int index = 1;

    if (index < argc && strcmp(argv[index], "-n") == 0) {
        state.no_dedup = 1;
        index++;
    }

    if (index < argc) {
        if (argv[index][0] == '-') {
            fprintf(stderr, "Usage: mydu [-n] [directory]\n");
            return 1;
        }

        directory = argv[index++];
    }

    if (index != argc) {
        fprintf(stderr, "Usage: mydu [-n] [directory]\n");
        return 1;
    }

    char *root = strdup(directory);

    if (root == NULL) {
        report_error("mydu: allocation", directory);
        return 1;
    }

    /* Strip trailing slashes before checking the root. */
    size_t length = strlen(root);

    while (length > 1 && root[length - 1] == '/')
        root[--length] = '\0';

    int status = scan_directory(root, &state);

    const char *unit =
        state.total >= 1048576 ? "MiB" : "KiB";

    double divisor =
        state.total >= 1048576 ? 1048576.0 : 1024.0;

    printf("Total: %" PRIuMAX " bytes (%.2f %s)\n",
           state.total,
           (double)state.total / divisor,
           unit);

    printf("Files: %zu\n", state.file_count);
    printf("Directories: %zu\n", state.directory_count);
    printf("Errors: %zu\n", state.errors);

    if (state.errors != 0 || status < 0)
        printf("Result: incomplete\n");

    free(root);
    free(state.files.items);
    free(state.directories.items);

    if (fflush(stdout) == EOF || ferror(stdout)) {
        report_error("mydu: output", directory);
        return 1;
    }

    return state.errors != 0 || status < 0 ? 1 : 0;
}

int directory_run(int argc, char **argv)
{
    if (argc > 0) {
        if (strcmp(argv[0], "myls") == 0)
            return run_myls(argc, argv);

        if (strcmp(argv[0], "mydu") == 0)
            return run_mydu(argc, argv);
    }

    fprintf(stderr, "Unknown directory command\n");

    return 1;
}
#define _POSIX_C_SOURCE 200809L

#include "dir_manager.h"
#include <dirent.h>
#include <errno.h>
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

int directory_run(int argc, char **argv)
{
    if (argc > 0 && strcmp(argv[0], "myls") == 0)
        return run_myls(argc, argv);

    fprintf(stderr, "Unknown directory command\n");

    return 1;
}
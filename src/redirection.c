#define _POSIX_C_SOURCE 200809L

#include "redirection.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    int original_fd;
    int saved_fd;
    int was_open;
} SavedDescriptor;

typedef struct {
    int *descriptors;
    size_t count;
    size_t capacity;
} DescriptorList;

static void report_path_error(const char *operation, const char *path)
{
    fprintf(stderr, "minishell: %s '%s': %s\n",
            operation, path, strerror(errno));
}

static void report_descriptor_error(const char *operation, int descriptor)
{
    fprintf(stderr, "minishell: %s descriptor %d: %s\n",
            operation, descriptor, strerror(errno));
}

static int open_redirection(const Redirection *redirection)
{
    int flags;

    if (redirection->path == NULL) {
        errno = EINVAL;
        return -1;
    }

    switch (redirection->type) {
    case REDIRECTION_INPUT:
        flags = O_RDONLY;
        break;
    case REDIRECTION_OUTPUT_TRUNCATE:
        flags = O_WRONLY | O_CREAT | O_TRUNC;
        break;
    case REDIRECTION_OUTPUT_APPEND:
        flags = O_WRONLY | O_CREAT | O_APPEND;
        break;
    default:
        return -1;
    }

    return open(redirection->path, flags, 0666);
}

static int descriptor_is_referenced(const Command *command, int descriptor)
{
    for (size_t i = 0; i < command->redirection_count; i++) {
        const Redirection *redirection = &command->redirections[i];

        if (redirection->target_fd == descriptor ||
            (redirection->type == REDIRECTION_DUPLICATE &&
             redirection->source_fd == descriptor))
            return 1;
    }
    return 0;
}

static int append_descriptor(DescriptorList *list, int descriptor)
{
    int *new_descriptors;
    size_t new_capacity;

    if (list->count == list->capacity) {
        new_capacity = list->capacity == 0 ? 8 : list->capacity * 2;
        if (new_capacity < list->capacity ||
            new_capacity > SIZE_MAX / sizeof(*list->descriptors)) {
            errno = EOVERFLOW;
            return -1;
        }
        new_descriptors = realloc(list->descriptors,
                                  new_capacity * sizeof(*list->descriptors));
        if (new_descriptors == NULL)
            return -1;
        list->descriptors = new_descriptors;
        list->capacity = new_capacity;
    }

    list->descriptors[list->count++] = descriptor;
    return 0;
}

static void close_descriptor_list(DescriptorList *list)
{
    for (size_t i = 0; i < list->count; i++) {
        if (close(list->descriptors[i]) == -1)
            report_descriptor_error("close temporary descriptor",
                                    list->descriptors[i]);
    }
    free(list->descriptors);
    list->descriptors = NULL;
    list->count = 0;
    list->capacity = 0;
}

static int collect_affected_descriptors(const Command *command,
                                        SavedDescriptor **saved,
                                        size_t *count)
{
    SavedDescriptor *items = NULL;
    size_t item_count = 0;

    for (size_t i = 0; i < command->redirection_count; i++) {
        const Redirection *redirection = &command->redirections[i];
        int descriptors[2] = {redirection->target_fd, -1};
        size_t descriptor_count = 1;

        if (redirection->type == REDIRECTION_DUPLICATE) {
            descriptors[1] = redirection->source_fd;
            descriptor_count = 2;
        }

        for (size_t j = 0; j < descriptor_count; j++) {
            int descriptor = descriptors[j];
            int open_state;

            if (descriptor < 0 ||
                (j == 1 && descriptor == descriptors[0]))
                continue;

            open_state = fcntl(descriptor, F_GETFD);
            if (open_state == -1 && errno != EBADF) {
                report_descriptor_error("inspect", descriptor);
                free(items);
                return -1;
            }

            int already_seen = 0;
            for (size_t k = 0; k < item_count; k++) {
                if (items[k].original_fd == descriptor) {
                    already_seen = 1;
                    break;
                }
            }
            if (already_seen)
                continue;

            SavedDescriptor *new_items = realloc(
                items, (item_count + 1) * sizeof(*items));
            if (new_items == NULL) {
                fprintf(stderr, "minishell: save descriptor state: %s\n",
                        strerror(errno));
                free(items);
                return -1;
            }
            items = new_items;
            items[item_count].original_fd = descriptor;
            items[item_count].saved_fd = -1;
            items[item_count].was_open = open_state != -1;
            item_count++;
        }
    }

    *saved = items;
    *count = item_count;
    return 0;
}

static int save_descriptors(const Command *command, SavedDescriptor *saved,
                            size_t count, DescriptorList *intermediate)
{
    for (size_t i = 0; i < count; i++) {
        int copy;

        if (!saved[i].was_open)
            continue;

        do {
            copy = dup(saved[i].original_fd);
            if (copy == -1) {
                report_descriptor_error("save", saved[i].original_fd);
                return -1;
            }
            if (!descriptor_is_referenced(command, copy))
                break;

            /* Keep collisions open so the next dup() skips them. */
            if (append_descriptor(intermediate, copy) != 0) {
                fprintf(stderr, "minishell: retain descriptor collision: %s\n",
                        strerror(errno));
                (void)close(copy);
                return -1;
            }
        } while (1);

        saved[i].saved_fd = copy;
    }
    return 0;
}

static int restore_descriptors(SavedDescriptor *saved, size_t count)
{
    int result = 0;

    for (size_t i = 0; i < count; i++) {
        if (saved[i].was_open && saved[i].saved_fd != -1) {
            if (dup2(saved[i].saved_fd, saved[i].original_fd) == -1) {
                report_descriptor_error("restore", saved[i].original_fd);
                result = -1;
            }
        } else if (!saved[i].was_open &&
                   close(saved[i].original_fd) == -1 && errno != EBADF) {
            report_descriptor_error("close originally closed descriptor",
                                    saved[i].original_fd);
            result = -1;
        }
    }

    for (size_t i = 0; i < count; i++) {
        if (saved[i].saved_fd != -1 && close(saved[i].saved_fd) == -1) {
            report_descriptor_error("close saved descriptor",
                                    saved[i].saved_fd);
            result = -1;
        }
    }
    return result;
}

int redirection_apply(const Command *command)
{
    if (command == NULL) {
        fprintf(stderr, "minishell: redirection command is null\n");
        return -1;
    }
    if (command->redirection_count != 0 && command->redirections == NULL) {
        fprintf(stderr, "minishell: redirection list is null\n");
        return -1;
    }

    for (size_t i = 0; i < command->redirection_count; i++) {
        const Redirection *redirection = &command->redirections[i];
        int descriptor;

        if (redirection->type == REDIRECTION_DUPLICATE) {
            if (dup2(redirection->source_fd, redirection->target_fd) == -1) {
                report_descriptor_error("duplicate", redirection->source_fd);
                return -1;
            }
            continue;
        }

        descriptor = open_redirection(redirection);
        if (descriptor == -1) {
            report_path_error("open", redirection->path);
            return -1;
        }

        if (descriptor != redirection->target_fd) {
            if (dup2(descriptor, redirection->target_fd) == -1) {
                report_descriptor_error("redirect", redirection->target_fd);
                if (close(descriptor) == -1)
                    report_descriptor_error("close", descriptor);
                return -1;
            }

            if (close(descriptor) == -1) {
                report_descriptor_error("close", descriptor);
                return -1;
            }
        }
    }

    return 0;
}

int redirection_run_parent(const Command *command,
                           ParentCommandCallback callback,
                           void *context)
{
    SavedDescriptor *saved = NULL;
    DescriptorList intermediate = {0};
    size_t saved_count = 0;
    int callback_status = -1;
    int restore_status;

    if (command == NULL || callback == NULL) {
        fprintf(stderr, "minishell: parent redirection received null input\n");
        return -1;
    }
    if (command->redirection_count != 0 && command->redirections == NULL) {
        fprintf(stderr, "minishell: parent redirection list is null\n");
        return -1;
    }

    if (collect_affected_descriptors(command, &saved, &saved_count) != 0)
        return -1;
    if (save_descriptors(command, saved, saved_count, &intermediate) != 0) {
        close_descriptor_list(&intermediate);
        (void)restore_descriptors(saved, saved_count);
        free(saved);
        return -1;
    }

    /* Do not move output buffered for the shell into a temporary destination. */
    if (fflush(NULL) == EOF) {
        fprintf(stderr, "minishell: flush before parent redirection: %s\n",
                strerror(errno));
        close_descriptor_list(&intermediate);
        (void)restore_descriptors(saved, saved_count);
        free(saved);
        return -1;
    }

    /* Reservations are needed only while dup() chooses backup descriptors. */
    close_descriptor_list(&intermediate);
    if (redirection_apply(command) == 0) {
        callback_status = callback(context);
        if (fflush(NULL) == EOF) {
            fprintf(stderr, "minishell: flush parent command output: %s\n",
                    strerror(errno));
            callback_status = -1;
        }
    }

    restore_status = restore_descriptors(saved, saved_count);
    free(saved);
    if (restore_status != 0)
        return -1;
    return callback_status;
}

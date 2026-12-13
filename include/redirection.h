#ifndef REDIRECTION_H
#define REDIRECTION_H

#include "shell.h"

/* Apply command redirections in the child process, in stored order. */
int redirection_apply(const Command *command);

/*
 * Execute a parent-process command with temporary redirections.  The callback
 * is called only after all redirections have been applied.  Its return value
 * is returned when restoration succeeds; -1 reports setup or restoration
 * failure.
 */
typedef int (*ParentCommandCallback)(void *context);
int redirection_run_parent(const Command *command,
                           ParentCommandCallback callback,
                           void *context);

#endif

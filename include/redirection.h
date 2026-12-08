#ifndef REDIRECTION_H
#define REDIRECTION_H

#include "shell.h"

/*
 * Apply command redirections in the child process, in stored order.
 * Returns 0 on success and -1 after reporting a system-call failure.
 *
 * Parent-process save/restore is intentionally not exposed here until the
 * instructor approves a descriptor-copy allocation mechanism.
 */
int redirection_apply(const Command *command);

#endif

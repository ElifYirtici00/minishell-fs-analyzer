/*
 * main.c – MiniShell & File System Analyzer
 *
 * Command dispatcher for Section 4.5 (file/link ops) and
 * Section 4.6 (I/O buffering benchmark).
 *
 * Supported commands:
 *   mylink    <existing> <new>
 *   mysymlink <target>   <linkname>
 *   myreadlink <linkname>
 *   mychmod   <mode>     <file>
 *   myumask   [mask]
 *   myunlink  <file>
 *   mybench   <src_file>
 *   exit / quit
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "file_ops.h"

/* Maximum tokens per command line */
#define MAX_ARGS 16

/* ─── simple line tokenizer ─── */
static int tokenize(char *line, char *argv[], int max_argc)
{
    int argc = 0;
    char *tok = strtok(line, " \t\r\n");
    while (tok && argc < max_argc - 1) {
        argv[argc++] = tok;
        tok = strtok(NULL, " \t\r\n");
    }
    argv[argc] = NULL;
    return argc;
}

/* ─── command dispatch table ─── */
typedef struct {
    const char *name;
    int (*handler)(int, char **);
} cmd_entry_t;

static const cmd_entry_t CMD_TABLE[] = {
    { "mylink",     cmd_mylink     },
    { "mysymlink",  cmd_mysymlink  },
    { "myreadlink", cmd_myreadlink },
    { "mychmod",    cmd_mychmod    },
    { "myumask",    cmd_myumask    },
    { "myunlink",   cmd_myunlink   },
    { "mybench",    cmd_mybench    },
    { NULL, NULL }
};

static void print_help(void)
{
    printf("MiniShell – File System Analyzer\n");
    printf("Available commands:\n");
    printf("  mylink    <existing> <new>       – create hard link\n");
    printf("  mysymlink <target>   <linkname>  – create symbolic link\n");
    printf("  myreadlink <linkname>            – read symlink target\n");
    printf("  mychmod   <octal>    <file>      – change file permissions\n");
    printf("  myumask   [octal]                – get/set process umask\n");
    printf("  myunlink  <file>                 – unlink (+ fd access demo)\n");
    printf("  mybench   <src_file>             – run I/O benchmark\n");
    printf("  help                             – this help\n");
    printf("  exit / quit                      – exit shell\n");
}

int main(void)
{
    char line[1024];
    char *argv[MAX_ARGS];

    printf("MiniShell & File System Analyzer\n");
    printf("Type 'help' for available commands, 'exit' to quit.\n\n");

    while (1) {
        printf("minishell> ");
        fflush(stdout);

        if (!fgets(line, sizeof(line), stdin)) {
            /* EOF (Ctrl-D) */
            printf("\n");
            break;
        }

        int argc = tokenize(line, argv, MAX_ARGS);
        if (argc == 0) continue;

        /* built-in control */
        if (strcmp(argv[0], "exit") == 0 || strcmp(argv[0], "quit") == 0) break;
        if (strcmp(argv[0], "help") == 0) { print_help(); continue; }

        /* dispatch */
        int found = 0;
        for (const cmd_entry_t *e = CMD_TABLE; e->name; e++) {
            if (strcmp(argv[0], e->name) == 0) {
                e->handler(argc, argv);
                found = 1;
                break;
            }
        }
        if (!found) {
            fprintf(stderr, "Unknown command: '%s'  (type 'help')\n", argv[0]);
        }
    }

    printf("Goodbye.\n");
    return 0;
}

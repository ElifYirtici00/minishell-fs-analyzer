/*
 * file_ops_driver.c - Standalone test driver for File Operations & I/O Benchmark
 *
 * Supports:
 *   1. Direct command execution: ./file_ops_driver <cmd> [args...]
 *   2. Interactive command loop: ./file_ops_driver
 *   3. Test helper mode:
 *        ./file_ops_driver --create-src <path> [size_bytes]
 *        ./file_ops_driver --bench-copy <src> <dst> <method:0-3> <buf_size>
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "file_ops.h"

#define MAX_ARGS 32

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

static void print_help(void)
{
    printf("File Operations & I/O Benchmark Test Driver\n");
    printf("Commands:\n");
    printf("  mylink <source> <target>\n");
    printf("  mysymlink <target> <link_name>\n");
    printf("  myreadlink <link_name>\n");
    printf("  mychmod <octal_mode> <file>\n");
    printf("  myumask <octal_mask>\n");
    printf("  myunlink <file>\n");
    printf("  mycat_bench <source> <target>\n");
    printf("  help\n");
    printf("  exit / quit\n");
}

int main(int argc, char *argv[])
{
    char line[4096];
    char *cmd_argv[MAX_ARGS];

    if (argc > 1) {
        if (strcmp(argv[1], "--create-src") == 0) {
            size_t sz = BENCH_MIN_SRC_SZ;
            if (argc < 3) {
                fprintf(stderr, "Usage: %s --create-src <path> [size]\n", argv[0]);
                return 1;
            }
            if (argc >= 4) {
                sz = (size_t)strtoull(argv[3], NULL, 10);
            }
            return bench_create_src(argv[2], sz) == 0 ? 0 : 1;
        }

        if (strcmp(argv[1], "--verify") == 0) {
            int verify_rc;
            if (argc != 4) {
                fprintf(stderr, "Usage: %s --verify <src> <dst>\n", argv[0]);
                return 1;
            }
            verify_rc = bench_verify(argv[2], argv[3]);
            return verify_rc == 1 ? 0 : (verify_rc == 0 ? 2 : 1);
        }

        if (strcmp(argv[1], "--bench-copy") == 0) {
            bench_result_t res;
            copy_method_t method;
            size_t bsz;
            if (argc != 6) {
                fprintf(stderr,
                        "Usage: %s --bench-copy <src> <dst> <method> <buf_size>\n",
                        argv[0]);
                return 1;
            }
            method = (copy_method_t)atoi(argv[4]);
            bsz = (size_t)strtoull(argv[5], NULL, 10);
            if (bench_copy(argv[2], argv[3], method, bsz, &res) != 0) {
                return 1;
            }
            if (!res.ok) {
                return 1;
            }
            /* Machine-readable copy-only timings for the E4 runner. */
            printf("RESULT,%.9f,%.9f,%.9f,%ld,%d\\n",
                   res.real_sec, res.user_sec, res.sys_sec,
                   res.bytes_out, res.ok);
            return 0;
        }

        int rc = file_operations_run(argc - 1, argv + 1);
        if (rc == 1) {
            fprintf(stderr, "Unknown command: '%s'\n", argv[1]);
            return 1;
        }
        return rc == 0 ? 0 : 1;
    }

    printf("File Operations Test Driver (interactive mode)\n");
    printf("Type 'help' for commands, 'exit' to quit.\n\n");

    while (1) {
        int cmd_argc;
        int rc;

        printf("file_ops> ");
        fflush(stdout);

        if (!fgets(line, sizeof(line), stdin)) {
            printf("\n");
            break;
        }

        cmd_argc = tokenize(line, cmd_argv, MAX_ARGS);
        if (cmd_argc == 0) {
            continue;
        }

        if (strcmp(cmd_argv[0], "exit") == 0 || strcmp(cmd_argv[0], "quit") == 0) {
            break;
        }
        if (strcmp(cmd_argv[0], "help") == 0) {
            print_help();
            continue;
        }

        rc = file_operations_run(cmd_argc, cmd_argv);
        if (rc == 1) {
            fprintf(stderr, "Unknown command: '%s'\n", cmd_argv[0]);
        }
    }

    return 0;
}

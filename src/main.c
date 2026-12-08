#include "shell.h"

int main(void)
{
    ShellState state = {
        .running = 1,
        .last_status = 0
    };

    return shell_run(&state);
}

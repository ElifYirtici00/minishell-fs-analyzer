#include "dir_manager.h"

int main(int argc, char **argv)
{
    argv[0] = "myls";

    return directory_run(argc, argv);
}
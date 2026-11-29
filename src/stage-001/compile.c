#include "compile.h"
#include "str.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static int
run_command(const char *program,
            char *const argv[])
{
        pid_t pid;
        int status;

        pid = fork();
        if (pid < 0) {
                fprintf(stderr, "could not start %s: %s\n",
                        program,
                        strerror(errno));
                return 1;
        }

        if (pid == 0) {
                execvp(program, argv);
                fprintf(stderr, "could not execute %s: %s\n",
                        program,
                        strerror(errno));
                _exit(127);
        }

        if (waitpid(pid, &status, 0) < 0) {
                fprintf(stderr, "could not wait for %s: %s\n",
                        program,
                        strerror(errno));
                return 1;
        }

        if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
                return 0;

        if (WIFEXITED(status)) {
                fprintf(stderr, "%s exited with status %d\n",
                        program,
                        WEXITSTATUS(status));
        } else if (WIFSIGNALED(status)) {
                fprintf(stderr, "%s terminated by signal %d\n",
                        program,
                        WTERMSIG(status));
        } else {
                fprintf(stderr, "%s failed\n", program);
        }

        return 1;
}

static int
output_paths(const char *asm_path,
             str        *object_path)
{
        size_t asm_path_len;

        asm_path_len = strlen(asm_path);

        if (asm_path_len < strlen(".asm")
            || strcmp(asm_path+asm_path_len-strlen(".asm"), ".asm")) {
                fprintf(stderr, "assembly path must end in .asm: %s\n", asm_path);
                return 1;
        }

        *object_path = str_from(asm_path);
        str_remove_range(object_path,
                         object_path->len-strlen(".asm"),
                         strlen(".asm"));
        str_concat(object_path, ".o");

        return 0;
}

int
compile_asm(const char *asm_path,
            int         link_c_runtime,
            char       *output_path)
{
        str object_path;
        char *nasm_argv[] = {
                "nasm",
                "-f",
                "elf64",
                "-o",
                NULL,
                NULL,
                NULL,
        };
        char *gcc_argv[] = {
                "gcc",
                "-no-pie",
                "-o",
                NULL,
                NULL,
                NULL,
        };
        char *ld_argv[] = {
                "ld",
                "-o",
                NULL,
                NULL,
                NULL,
        };
        char *asm_path_copy;
        char default_output_path[] = "a.out";
        char *executable_path;
        int result;

        object_path = str_create();

        if (output_paths(asm_path, &object_path)) {
                str_destroy(&object_path);
                return 1;
        }

        asm_path_copy = strdup(asm_path);
        if (!asm_path_copy) {
                fprintf(stderr, "could not allocate assembly path: %s\n",
                        strerror(errno));
                str_destroy(&object_path);
                return 1;
        }

        nasm_argv[4] = object_path.chars;
        nasm_argv[5] = asm_path_copy;

        result = run_command("nasm", nasm_argv);

        if (!result) {
                executable_path = output_path
                        ? output_path
                        : default_output_path;

                if (link_c_runtime) {
                        gcc_argv[3] = executable_path;
                        gcc_argv[4] = object_path.chars;
                        result = run_command("gcc", gcc_argv);
                } else {
                        ld_argv[2] = executable_path;
                        ld_argv[3] = object_path.chars;
                        result = run_command("ld", ld_argv);
                }
        }

        str_destroy(&object_path);
        free(asm_path_copy);

        return result;
}

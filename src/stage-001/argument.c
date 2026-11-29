#include "argument.h"
#include "error.h"
#include "io.h"
#include "flags.h"
#include "config.h"
#include "global.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

static char *
argument_eat(int *argc, char ***argv)
{
        if (*argc <= 0)
                return NULL;
        --(*argc);
        char *cur = **argv;
        (*argv)++;
        return cur;
}

argument *
argument_alloc(int    argc,
               char **argv,
               int    skip_first)
{
        if (skip_first)
                --argc, ++argv;

        argument *hd = NULL, *tl = NULL;

        while (argc > 0) {
                argument *it = (argument *)malloc(sizeof(argument));
                it->s = NULL;
                it->h = 0;
                it->eq = NULL;
                it->n = NULL;

                char *arg = strdup(argument_eat(&argc, &argv));

                if (arg[0] == '-' && arg[1] && arg[1] == '-') {
                        it->h = 2;
                        arg += 2;
                } else if (arg[0] == '-') {
                        it->h = 1;
                        ++arg;
                } else {
                        it->h = 0;
                }

                for (size_t i = 0; arg[i]; ++i) {
                        if (arg[i] == '=') {
                                arg[i] = '\0';
                                it->eq = strdup(arg+i+1);
                                break;
                        }
                }

                it->s = strdup(arg);

                if (!hd && !tl) {
                        hd = tl = it;
                } else {
                        argument *tmp = tl;
                        tl = it;
                        tmp->n = tl;
                }
        }

        return hd;
}

void
argument_free(argument *arg)
{
        while (arg) {
                free(arg->s);
                free(arg->eq);
                argument *tmp = arg;
                arg = arg->n;
                free(tmp);
        }
}

static void
usage(void)
{
        printf("NihiL version " VERSION ", Copyright (C) 2026 malloc-nbytes\n");
        printf("NihiL comes with ABSOLUTELY NO WARRANTY.\n");
        printf("This is free software, and you are welcome to redistribute it\n");
        printf("under certain conditions; see option --copying\n\n");

        printf("Compilation Information:\n");
        printf("| cc: " COMPILER "\n");
        printf("| prefix: " PREFIX "\n\n");

        printf("Github repository: https://github.com/malloc-nbytes/NihiL.git\n\n");

        printf("Send bug reports to:\n");
        printf("  - https://github.com/malloc-nbytes/NihiL/issues\n");
        printf("  - or zdhdev@yahoo.com\n\n");

        printf("Usage: NihiL [OPTIONS...] [FILEPATH] [+<lineno>]\n");
        printf("Options:\n");
        printf("  -h, --help             show this information\n");
        printf("  -v, --version          show only version information\n");
        printf("  -o FILE                 write the executable to FILE\n");
        printf("      --copying          show copying information\n");
        printf("      --verbose          print all available output\n");
        printf("      --lc               enable the C runtime\n");
        exit(0);
}

static void
parse_2hy_option(argument **a)
{
        const char *s = (*a)->s;

        if (!strcmp(s, FLAG_2HY_HELP))
                usage();
        else if (!strcmp(s, FLAG_2HY_VERBOSE))
                g_config.flags |= FLAG_VERBOSE;
        else if (!strcmp(s, FLAG_2HY_LC))
                g_config.flags |= FLAG_LC;
        else
                fatal("unknown flag --%s", s);
}

static void
parse_1hy_option(argument **a)
{
        const char *s = (*a)->s;

        for (size_t i = 0; s[i]; ++i) {
                switch (s[i]) {
                case FLAG_1HY_HELP:
                        usage();
                        break;
                case FLAG_1HY_VERBOSE:
                        g_config.flags |= FLAG_VERBOSE;
                        break;
                default:
                        fatal("unknown flag -%c", s[i]);
                }
        }
}

char *
parse_args(int argc,
           char *argv[],
           char **output_path)
{
        char     *filename;
        argument *hd;
        argument *it;

        filename = NULL;
        *output_path = NULL;
        hd       = argument_alloc(argc, argv, 1);
        it       = hd;

        while (it) {
                if (it->h == 1 && !strcmp(it->s, "o")) {
                        if (!it->n || it->n->h != 0)
                                fatal("-o requires an output filename");
                        if (*output_path)
                                fatal("only one output filename is supported");

                        it = it->n;
                        *output_path = strdup(it->s);
                } else if (it->h == 1)
                        parse_1hy_option(&it);
                else if (it->h == 2)
                        parse_2hy_option(&it);
                else if (filename)
                        fatal("only one filename is supported");
                else if (file_exists(it->s))
                        filename = strdup(get_realpath(it->s));
                else
                        filename = strdup(it->s);
                it = it->n;
        }

        return filename;
}

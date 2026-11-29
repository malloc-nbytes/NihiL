#include "lexer.h"
#include "parser.h"
#include "semantic.h"
#include "str.h"
#include "tac.h"
#include "codegen.h"
#include "compile.h"
#include "mem.h"
#include "types.h"
#include "io.h"
#include "argument.h"
#include "flags.h"
#include "global.h"

#include <assert.h>
#include <string.h>
#include <errno.h>
#include <stdio.h>

static void
init(void)
{
        init_lexer_translation_unit();
        init_types_translation_unit();
}

int
main(int argc, char **argv)
{
        char *filepath;
        char *output_path;
        str asm_fd_literal;
        FILE *asm_fd;
        lexer l;
        parser p;
        semantic_checker checker;
        tac_program tac;

        filepath = parse_args(argc, argv, &output_path);

        if (!filepath)
                return 0;

        if (!file_exists(filepath)) {
                fprintf(stderr, "could not find filepath `%s'\n", filepath);
                return 1;
        }

        init();

        l = lex_file(filepath, load_file(filepath));

        if (g_config.flags & FLAG_VERBOSE)
                lexer_dump(l);

        p = parse(MOVE(&l));

        if (p.error.set) {
                fprintf(stderr, "%s\n", comperr_format(p.error));
                return 1;
        }

        checker = semantic_analysis(MOVE(&p));

        if (checker.errors.len) {
                for (size_t i = 0; i < checker.errors.len; ++i)
                        fprintf(stderr, "%s\n",
                                comperr_format(checker.errors.data[i]));
                return 1;
        }

        tac = tac_compile(&checker);

        if (g_config.flags & FLAG_VERBOSE)
                tac_dump(&tac, stdout);

        asm_fd_literal = str_from_fmt("%s.asm", filepath);
        create_file(asm_fd_literal.chars, 1);

        asm_fd = fopen(asm_fd_literal.chars, "w");

        if (!asm_fd) {
                fprintf(stderr, "error: %s\n", strerror(errno));
                return 1;
        }

        if (codegen(&tac, COMPILATION_TARGET_X86_64_SYSV_NASM, asm_fd)) {
                fprintf(stderr, "could not compile ASM: %s\n", strerror(errno));
                fclose(asm_fd);
                tac_destroy(&tac);
                str_destroy(&asm_fd_literal);
                return 1;
        }

        fclose(asm_fd);
        tac_destroy(&tac);

        if (compile_asm(asm_fd_literal.chars,
                        g_config.flags & FLAG_LC,
                        output_path)) {
                str_destroy(&asm_fd_literal);
                return 1;
        }

        str_destroy(&asm_fd_literal);

        return 0;
}

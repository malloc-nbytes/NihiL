#include "lexer.h"
#include "parser.h"
#include "semantic.h"
#include "tac.h"
#include "codegen.h"
#include "mem.h"
#include "types.h"
#include "io.h"
#include "argument.h"
#include "flags.h"
#include "global.h"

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
        parse_args(argc, argv);

        init();

        lexer l = lex_file("1.nl", load_file("1.nl"));

        if (g_config.flags & FLAG_VERBOSE)
                lexer_dump(l);

        parser p = parse(MOVE(&l));

        if (p.error.set) {
                fprintf(stderr, "%s\n", comperr_format(p.error));
                return 1;
        }

        semantic_checker checker = semantic_analysis(MOVE(&p));

        if (checker.errors.len) {
                for (size_t i = 0; i < checker.errors.len; ++i)
                        fprintf(stderr, "%s\n",
                                comperr_format(checker.errors.data[i]));
                return 1;
        }

        tac_program tac = tac_compile(&checker);

        if (g_config.flags & FLAG_VERBOSE)
                tac_dump(&tac, stdout);

        if (codegen(&tac,
                    COMPILATION_TARGET_X86_64_SYSV_NASM,
                    stdout)) {
                tac_destroy(&tac);
                return 1;
        }

        tac_destroy(&tac);

        return 0;
}

#ifndef CODEGEN_H_INCLUDED
#define CODEGEN_H_INCLUDED

#include "tac.h"

#include <stdio.h>

typedef enum {
        COMPILATION_TARGET_X86_64_SYSV_NASM = 0,
} compilation_target;

int codegen(const tac_program  *program,
            compilation_target  target,
            FILE               *stream);

#endif // CODEGEN_H_INCLUDED

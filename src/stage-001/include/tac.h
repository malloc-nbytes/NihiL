#ifndef TAC_H_INCLUDED
#define TAC_H_INCLUDED

#include "arena.h"
#include "array.h"
#include "semantic.h"

#include <stdint.h>
#include <stdio.h>

typedef enum {
        TAC_VALUE_VOID = 0,
        TAC_VALUE_INTEGER,
        TAC_VALUE_STRING,
        TAC_VALUE_LOCAL,
        TAC_VALUE_TEMP,
        TAC_VALUE_FUNCTION,
} tac_value_kind;

typedef struct {
        tac_value_kind k;
        size_t id;
        sv name;
        type *ty;
        int64_t integer;
} tac_value;

ARRAY_DEFINE(tac_value *, tac_valuep_ar);

typedef enum {
        TAC_BINARY_ADD = 0,
        TAC_BINARY_SUB,
        TAC_BINARY_MUL,
        TAC_BINARY_DIV,
        TAC_BINARY_REM,
        TAC_BINARY_BIT_AND,
        TAC_BINARY_BIT_OR,
        TAC_BINARY_EQ,
        TAC_BINARY_NE,
        TAC_BINARY_LT,
        TAC_BINARY_LE,
        TAC_BINARY_GT,
        TAC_BINARY_GE,
} tac_binary_kind;

typedef enum {
        TAC_INSTRUCTION_COPY = 0,
        TAC_INSTRUCTION_BINARY,
        TAC_INSTRUCTION_CALL,
        TAC_INSTRUCTION_ADDRESS,
        TAC_INSTRUCTION_LOAD,
        TAC_INSTRUCTION_STORE,
} tac_instruction_kind;

typedef struct {
        tac_value *dst;
        tac_value *src;
} tac_copy;

typedef struct {
        tac_value *dst;
        tac_binary_kind k;
        tac_value *lhs;
        tac_value *rhs;
} tac_binary;

typedef struct {
        tac_value *dst; // NULL when the callee reutnrs void
        tac_value *callee;
        tac_valuep_ar args;
} tac_call;

typedef struct {
        tac_value *dst;
        tac_value *src;
} tac_address;

typedef struct {
        tac_value *dst;
        tac_value *address;
} tac_load;

typedef struct {
        tac_value *address;
        tac_value *src;
} tac_store;

typedef struct {
        tac_instruction_kind k;

        union {
                tac_copy copy;
                tac_binary binary;
                tac_call call;
                tac_address address;
                tac_load load;
                tac_store store;
        };
} tac_instruction;

ARRAY_DEFINE(tac_instruction, tac_instruction_ar);

typedef enum {
        TAC_TERMINATOR_JUMP = 0,
        TAC_TERMINATOR_BRANCH,
        TAC_TERMINATOR_RETURN,
        TAC_TERMINATOR_UNREACHABLE,
} tac_terminator_kind;

typedef struct tac_block tac_block;

typedef struct {
        tac_terminator_kind k;

        union {
                struct {
                        tac_block *target;
                } jump;

                struct {
                        tac_value *cond;
                        tac_block *then;
                        tac_block *else_;
                } branch;

                struct {
                        tac_value *value; // NULL for `return;`
                } return_;
        };
} tac_terminator;

struct tac_block {
        size_t id;
        tac_instruction_ar instructions;
        tac_terminator terminator;
        int terminated;
};

ARRAY_DEFINE(tac_block *, tac_blockp_ar);

typedef struct {
        sv name;
        tac_valuep_ar params;
        tac_blockp_ar blocks;
        tac_block *entry;
} tac_function;

ARRAY_DEFINE(tac_function *, tac_functionp_ar);

typedef struct {
        tac_functionp_ar functions;
        arena a;
} tac_program;

tac_program tac_compile(semantic_checker *checker);
void tac_destroy(tac_program *program);
void tac_dump(const tac_program *program, FILE *stream);

#endif // TAC_H_INCLUDED

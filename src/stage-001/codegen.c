#include "codegen.h"
#include "tac.h"
#include "array.h"
#include "global.h"
#include "flags.h"

#include <assert.h>
#include <stddef.h>
#include <string.h>
#include <inttypes.h>

/*
 * rax - return value; quotient; comparison materialization
 * rdx - division high half; remainder
 * rdi - arg1
 * rsi - arg2
 * rcx - arg3
 * r8  - arg4
 * r9  - arg5
 * r10 - instruction scratch
 * r11 - instruction scratch
 * rbp - frame pointer
 * rsp - stack pointer
*/

typedef enum {
        VALUE_LOCATION_REGISTER = 0,
        VALUE_LOCATION_STACK,
} value_location_kind;

typedef struct {
        value_location_kind k;

        union {
                const char *reg;
                size_t stack_slot;
        };
} value_location;

typedef struct {
        tac_value *value;
        size_t start;
        size_t end;
        value_location location;
} live_interval;

ARRAY_DEFINE(live_interval, live_interval_ar);

typedef struct {
        tac_value *value;
        size_t id;
} string_literal;

ARRAY_DEFINE(string_literal, string_literal_ar);

static const char *const allocatable_registers[] = {
        "rbx",
        "r12",
        "r13",
        "r14",
        "r15",
};

static const char *const integer_argument_registers[] = {
        "rdi",
        "rsi",
        "rdx",
        "rcx",
        "r8",
        "r9",
};

static size_t
block_instruction_count(const tac_block *block)
{
        return block->instructions.len+1;
}

static int
type_is_signed(const type *ty)
{
        return ty->k == TYPE_KIND_I8
                || ty->k == TYPE_KIND_I16
                || ty->k == TYPE_KIND_I32
                || ty->k == TYPE_KIND_I64;
}

static int
value_needs_location(const tac_value *value)
{
        return value->k == TAC_VALUE_LOCAL || value->k == TAC_VALUE_TEMP;
}

static live_interval *
interval_lookup(live_interval_ar *intervals,
                tac_value        *value)
{
        for (size_t i = 0; i < intervals->len; ++i) {
                if (intervals->data[i].value == value)
                        return &intervals->data[i];
        }

        return NULL;
}

static const live_interval *
interval_lookup_const(const live_interval_ar *intervals,
                      const tac_value        *value)
{
        for (size_t i = 0; i < intervals->len; ++i) {
                if (intervals->data[i].value == value)
                        return &intervals->data[i];
        }

        return NULL;
}

static void
touch_value(live_interval_ar *intervals,
            tac_value        *value,
            size_t            position)
{
        live_interval *interval;

        if (!value)
                return;

        if (!value_needs_location(value))
                return;

        interval = interval_lookup(intervals, value);
        if (interval) {
                if (position > interval->end)
                        interval->end = position;
                return;
        }

        array_append(*intervals, ((live_interval) {
                .value = value,
                .start = position,
                .end = position,
                .location = {0},
        }));
}

static void
touch_instruction(live_interval_ar      *intervals,
                  const tac_instruction *instruction,
                  size_t                 position)
{
        switch (instruction->k) {
        case TAC_INSTRUCTION_COPY:
                touch_value(intervals, instruction->copy.dst, position);
                touch_value(intervals, instruction->copy.src, position);
                return;
        case TAC_INSTRUCTION_BINARY:
                touch_value(intervals, instruction->binary.dst, position);
                touch_value(intervals, instruction->binary.lhs, position);
                touch_value(intervals, instruction->binary.rhs, position);
                return;
        case TAC_INSTRUCTION_CALL:
                touch_value(intervals, instruction->call.dst, position);
                touch_value(intervals, instruction->call.callee, position);

                for (size_t i = 0; i < instruction->call.args.len; ++i)
                        touch_value(intervals, instruction->call.args.data[i], position);

                return;
        case TAC_INSTRUCTION_ADDRESS:
                touch_value(intervals, instruction->address.dst, position);
                touch_value(intervals, instruction->address.src, position);
                return;
        case TAC_INSTRUCTION_LOAD:
                touch_value(intervals, instruction->load.dst, position);
                touch_value(intervals, instruction->load.address, position);
                return;
        case TAC_INSTRUCTION_STORE:
                touch_value(intervals, instruction->store.address, position);
                touch_value(intervals, instruction->store.src, position);
                return;
        }

        assert(!"codegen: unknown TAC instruction kind");
}

static void
touch_terminator(live_interval_ar     *intervals,
                 const tac_terminator *terminator,
                 size_t                position)
{
        switch (terminator->k) {
        case TAC_TERMINATOR_JUMP:
        case TAC_TERMINATOR_UNREACHABLE:
                return;
        case TAC_TERMINATOR_BRANCH:
                touch_value(intervals, terminator->branch.cond, position);
                return;
        case TAC_TERMINATOR_RETURN:
                touch_value(intervals, terminator->return_.value, position);
                return;
        }

        assert(!"codegen: unknown TAC terminator kind");
}

static int
interval_compare_start(const void *lhs,
                       const void *rhs)
{
        const live_interval *a;
        const live_interval *b;

        a = lhs;
        b = rhs;

        if (a->start < b->start)
                return -1;
        if (a->start > b->start)
                return 1;

        return 0;
}

static live_interval_ar
build_intervals(const tac_function *function)
{
        live_interval_ar intervals;
        size_t position;

        intervals = array_empty_explicit(live_interval_ar);
        position = 0;

        for (size_t i = 0; i < function->params.len; ++i)
                touch_value(&intervals, function->params.data[i], position);

        for (size_t i = 0; i < function->blocks.len; ++i) {
                const tac_block *block;

                block = function->blocks.data[i];

                for (size_t j = 0; j < block->instructions.len; ++j)
                        touch_instruction(&intervals, &block->instructions.data[j], position+j);

                touch_terminator(&intervals, &block->terminator, position+block->instructions.len);

                position += block_instruction_count(block);
        }

        qsort(intervals.data,
              intervals.len,
              sizeof(*intervals.data),
              interval_compare_start);

        return intervals;
}

static void
expire_old_intervals(live_interval_ar  *active,
                     size_t             position,
                     const char       **free_registers,
                     size_t            *free_count)
{
        size_t write;

        write = 0;

        for (size_t i = 0; i < active->len; ++i) {
                live_interval interval;

                interval = active->data[i];

                if (interval.end < position) {
                        free_registers[(*free_count)++] = interval.location.reg;
                } else {
                        active->data[write++] = interval;
                }
        }

        active->len = write;
}

static size_t
latest_ending_interval(const live_interval_ar *active)
{
        size_t latest;

        assert(active->len != 0);

        latest = 0;

        for (size_t i = 1; i < active->len; ++i) {
                if (active->data[i].end > active->data[latest].end)
                        latest = i;
        }

        return latest;
}

static size_t
stack_slot_count(const type *ty)
{
        size_t bytes;

        assert(ty->size != 0);

        bytes = (ty->size+7) & ~(size_t)7;

        return bytes/8;
}

static size_t
linear_scan_allocate(live_interval_ar *intervals)
{
        live_interval_ar active;
        const char *free_registers[sizeof(allocatable_registers)
                                   /sizeof(allocatable_registers[0])];
        size_t free_count;
        size_t next_stack_slot;

        active = array_empty_explicit(live_interval_ar);
        free_count = sizeof(free_registers)/sizeof(free_registers[0]);
        next_stack_slot = 0;

        for (size_t i = 0; i < intervals->len; ++i) {
                live_interval *interval;

                interval = &intervals->data[i];

                if (interval->value->k != TAC_VALUE_LOCAL)
                        continue;

                interval->location = (value_location) {
                        .k = VALUE_LOCATION_STACK,
                        .stack_slot = next_stack_slot,
                };
                next_stack_slot += stack_slot_count(interval->value->ty);
        }

        for (size_t i = 0; i < free_count; ++i)
                free_registers[i] = allocatable_registers[i];

        for (size_t i = 0; i < intervals->len; ++i) {
                live_interval *current;

                current = &intervals->data[i];

                if (current->value->k == TAC_VALUE_LOCAL)
                        continue;

                expire_old_intervals(&active,
                                     current->start,
                                     free_registers,
                                     &free_count);

                if (free_count != 0) {
                        current->location = (value_location) {
                                .k = VALUE_LOCATION_REGISTER,
                                .reg = free_registers[--free_count],
                        };
                        array_append(active, *current);
                        continue;
                }

                {
                        size_t victim_index;
                        live_interval *victim;

                        victim_index = latest_ending_interval(&active);
                        victim = &active.data[victim_index];

                        if (victim->end > current->end) {
                                current->location = victim->location;
                                victim->location = (value_location) {
                                        .k = VALUE_LOCATION_STACK,
                                        .stack_slot = next_stack_slot++,
                                };
                                active.data[victim_index] = *current;
                        } else {
                                current->location = (value_location) {
                                        .k = VALUE_LOCATION_STACK,
                                        .stack_slot = next_stack_slot++,
                                };
                        }
                }
        }

        array_free(active);

        return next_stack_slot;
}

static size_t
frame_size(size_t spill_slot_count)
{
        size_t bytes;

        /*
         * Five pushes after rbp leave rsp misaligned by eight bytes.
         * Reserve an odd multiple of eight bytes so calls begin aligned.
        */
        bytes = spill_slot_count*8;
        bytes = (bytes+15) & ~(size_t)15;

        return bytes+8;
}

static void
dump_sv(FILE *stream,
        sv    value)
{
        (void)fprintf(stream, "%.*s", (int)value.len, value.s);
}

static void
dump_function_name(FILE             *stream,
                   const tac_value  *value)
{
        assert(value->k == TAC_VALUE_FUNCTION);
        dump_sv(stream, value->name);
}

static void
dump_stack_slot(FILE   *stream,
                size_t  slot)
{
        (void)fprintf(stream, "qword [rbp-%zu]", (slot+1)*8);
}

static void
emit_normalize(FILE       *stream,
               const char *reg,
               const type *ty)
{
        const char *reg8;
        const char *reg16;
        const char *reg32;

        if (!strcmp(reg, "rax")) {
                reg8 = "al";
                reg16 = "ax";
                reg32 = "eax";
        } else if (!strcmp(reg, "r10")) {
                reg8 = "r10b";
                reg16 = "r10w";
                reg32 = "r10d";
        } else if (!strcmp(reg, "r11")) {
                reg8 = "r11b";
                reg16 = "r11w";
                reg32 = "r11d";
        } else {
                assert(!"emit_normalize requires rax or r10");
                return;
        }

        switch (ty->k) {
        case TYPE_KIND_I8:
                fprintf(stream,
                        "        movsx %s, %s\n",
                        reg,
                        reg8);
                return;

        case TYPE_KIND_U8:
                fprintf(stream,
                        "        movzx %s, %s\n",
                        reg,
                        reg8);
                return;

        case TYPE_KIND_I16:
                fprintf(stream,
                        "        movsx %s, %s\n",
                        reg,
                        reg16);
                return;

        case TYPE_KIND_U16:
                fprintf(stream,
                        "        movzx %s, %s\n",
                        reg,
                        reg16);
                return;

        case TYPE_KIND_I32:
                fprintf(stream,
                        "        movsxd %s, %s\n",
                        reg,
                        reg32);
                return;

        case TYPE_KIND_U32:
                fprintf(stream,
                        "        mov %s, %s\n",
                        reg32,
                        reg32);
                return;

        case TYPE_KIND_I64:
        case TYPE_KIND_U64:
        case TYPE_KIND_SIZE_T:
        case TYPE_KIND_PTR:
                return;

        default:
                assert(!"cannot normalize this TAC value type");
                return;
        }
}

static void
emit_load_value(FILE                    *stream,
                const live_interval_ar  *intervals,
                const string_literal_ar *strings,
                const tac_value         *value,
                const char              *dst)
{
        const live_interval *interval;

        switch (value->k) {
        case TAC_VALUE_INTEGER:
                fprintf(stream, "        mov %s, %" PRId64 "\n",
                        dst, value->integer);
                emit_normalize(stream, dst, value->ty);
                return;
        case TAC_VALUE_STRING:
                for (size_t i = 0; i < strings->len; ++i) {
                        if (strings->data[i].value == value) {
                                fprintf(stream, "        lea %s, [rel Lstring.%zu]\n",
                                        dst, strings->data[i].id);
                                return;
                        }
                }
                assert(!"string literal missing from data section");
                return;
        case TAC_VALUE_LOCAL:
        case TAC_VALUE_TEMP:
                if (value->ty->k == TYPE_KIND_ARRAY) {
                        assert(!"array object used where a scalar value is required");
                        return;
                }

                interval = interval_lookup_const(intervals, value);
                assert(interval != NULL);

                if (interval->location.k == VALUE_LOCATION_REGISTER)
                        fprintf(stream, "        mov %s, %s\n",
                                dst, interval->location.reg);
                else {
                        fprintf(stream, "        mov %s, ", dst);
                        dump_stack_slot(stream, interval->location.stack_slot);
                        fprintf(stream, "\n");
                }

                return;
        case TAC_VALUE_FUNCTION:
                fprintf(stream, "        lea %s, [rel ", dst);
                dump_function_name(stream, value);
                fprintf(stream, "]\n");
                return;
        case TAC_VALUE_VOID:
                assert(!"codegen: void value cannot be loaded");
                return;
        }

        assert(!"codegen: unknown TAC value kind");
}

static void
emit_store_indirect(FILE       *stream,
                    const type *ty,
                    const char *address,
                    const char *src)
{
        assert(!strcmp(src, "r11"));

        switch (ty->k) {
        case TYPE_KIND_I8:
        case TYPE_KIND_U8:
                fprintf(stream, "        mov byte [%s], r11b\n", address);
                return;
        case TYPE_KIND_I16:
        case TYPE_KIND_U16:
                fprintf(stream, "        mov word [%s], r11w\n", address);
                return;
        case TYPE_KIND_I32:
        case TYPE_KIND_U32:
                fprintf(stream, "        mov dword [%s], r11d\n", address);
                return;
        case TYPE_KIND_I64:
        case TYPE_KIND_U64:
        case TYPE_KIND_SIZE_T:
        case TYPE_KIND_PTR:
                fprintf(stream, "        mov qword [%s], r11\n", address);
                return;
        default:
                assert(!"cannot store this indirect value type");
                return;
        }
}

static void
emit_load_indirect(FILE       *stream,
                   const type *ty,
                   const char *address,
                   const char *dst)
{
        switch (ty->k) {
        case TYPE_KIND_I8:
                fprintf(stream, "        movsx %s, byte [%s]\n", dst, address);
                return;
        case TYPE_KIND_U8:
                fprintf(stream, "        movzx %s, byte [%s]\n", dst, address);
                return;
        case TYPE_KIND_I16:
                fprintf(stream, "        movsx %s, word [%s]\n", dst, address);
                return;
        case TYPE_KIND_U16:
                fprintf(stream, "        movzx %s, word [%s]\n", dst, address);
                return;
        case TYPE_KIND_I32:
                fprintf(stream, "        movsxd %s, dword [%s]\n", dst, address);
                return;
        case TYPE_KIND_U32:
                assert(!strcmp(dst, "r10") || !strcmp(dst, "r11"));
                fprintf(stream, "        mov %s, dword [%s]\n",
                        !strcmp(dst, "r10") ? "r10d" : "r11d",
                        address);
                return;
        case TYPE_KIND_I64:
        case TYPE_KIND_U64:
        case TYPE_KIND_SIZE_T:
        case TYPE_KIND_PTR:
                fprintf(stream, "        mov %s, qword [%s]\n", dst, address);
                return;
        default:
                assert(!"cannot load this indirect value type");
                return;
        }
}

static void
emit_address_of_local(FILE                   *stream,
                      const live_interval_ar *intervals,
                      const tac_value        *local,
                      const char             *dst)
{
        const live_interval *interval;

        assert(local->k == TAC_VALUE_LOCAL);

        interval = interval_lookup_const(intervals, local);

        assert(interval != NULL);
        assert(interval->location.k == VALUE_LOCATION_STACK);

        fprintf(stream, "        lea %s, [rbp-%zu]\n",
                dst, (interval->location.stack_slot+1)*8);
}

static void
emit_store_value(FILE                   *stream,
                 const live_interval_ar *intervals,
                 const tac_value        *value,
                 const char             *src)
{
        const live_interval *interval;

        assert(value_needs_location(value));

        interval = interval_lookup_const(intervals, value);
        assert(interval != NULL);

        if (interval->location.k == VALUE_LOCATION_REGISTER)
                fprintf(stream, "        mov %s, %s\n",
                        interval->location.reg, src);
        else {
                fprintf(stream, "        mov ");
                dump_stack_slot(stream, interval->location.stack_slot);
                fprintf(stream, ", %s\n", src);
        }
}

static void
emit_binary(FILE                    *stream,
            const live_interval_ar  *intervals,
            const string_literal_ar *strings,
            const tac_binary        *binary)
{
        const char *setcc;
        int signed_operation;

        emit_load_value(stream, intervals, strings, binary->lhs, "r10");
        emit_load_value(stream, intervals, strings, binary->rhs, "r11");

        if ((binary->k == TAC_BINARY_ADD || binary->k == TAC_BINARY_SUB)
            && binary->lhs->ty->k == TYPE_KIND_PTR) {
                const type_ptr *ptr;

                ptr = (const type_ptr *)binary->lhs->ty;
                fprintf(stream, "        imul r11, %zu\n",
                        ptr->to->size);
        } else if (binary->k == TAC_BINARY_ADD
                   && binary->rhs->ty->k == TYPE_KIND_PTR) {
                const type_ptr *ptr;

                ptr = (type_ptr *)binary->rhs->ty;
                fprintf(stream, "        imul r10, %zu\n", ptr->to->size);
        }

        signed_operation = type_is_signed(binary->lhs->ty);

        switch (binary->k) {
        case TAC_BINARY_ADD:
                fprintf(stream, "        add r10, r11\n");
                break;

        case TAC_BINARY_SUB:
                fprintf(stream, "        sub r10, r11\n");
                break;

        case TAC_BINARY_MUL:
                fprintf(stream, "        imul r10, r11\n");
                break;

        case TAC_BINARY_DIV:
        case TAC_BINARY_REM:
                fprintf(stream, "        mov rax, r10\n");

                if (signed_operation) {
                        fprintf(stream, "        cqo\n");
                        fprintf(stream, "        idiv r11\n");
                } else {
                        fprintf(stream, "        xor edx, edx\n");
                        fprintf(stream, "        div r11\n");
                }

                if (binary->k == TAC_BINARY_REM)
                        fprintf(stream, "        mov r10, rdx\n");
                else
                        fprintf(stream, "        mov r10, rax\n");
                break;

        case TAC_BINARY_BIT_AND:
                fprintf(stream, "        and r10, r11\n");
                break;

        case TAC_BINARY_BIT_OR:
                fprintf(stream, "        or r10, r11\n");
                break;

        case TAC_BINARY_EQ:
                setcc = "sete";
                goto comparison;

        case TAC_BINARY_NE:
                setcc = "setne";
                goto comparison;

        case TAC_BINARY_LT:
                setcc = signed_operation ? "setl" : "setb";
                goto comparison;

        case TAC_BINARY_LE:
                setcc = signed_operation ? "setle" : "setbe";
                goto comparison;

        case TAC_BINARY_GT:
                setcc = signed_operation ? "setg" : "seta";
                goto comparison;

        case TAC_BINARY_GE:
                setcc = signed_operation ? "setge" : "setae";
                goto comparison;
        }

        goto store;

comparison:
        fprintf(stream, "        cmp r10, r11\n");
        fprintf(stream, "        %s al\n", setcc);
        fprintf(stream, "        movzx r10, al\n");

store:
        emit_normalize(stream, "r10", binary->dst->ty);
        emit_store_value(stream, intervals, binary->dst, "r10");
}

static void
emit_call(FILE                    *stream,
          const live_interval_ar  *intervals,
          const string_literal_ar *strings,
          const tac_call          *call)
{
        size_t stack_argument_count;
        size_t stack_bytes;

        stack_argument_count = call->args.len > 6 ? call->args.len-6 : 0;
        stack_bytes = stack_argument_count*8;

        if (stack_argument_count & 1)
                stack_bytes += 8;

        if (stack_bytes != 0)
                fprintf(stream, "        sub rsp, %zu\n", stack_bytes);

        for (size_t i = 6; i < call->args.len; ++i) {
                emit_load_value(stream,
                                intervals,
                                strings,
                                call->args.data[i],
                                "r10");
                fprintf(stream,
                        "        mov qword [rsp+%zu], r10\n",
                        (i-6)*8);
        }

        for (size_t i = 0; i < call->args.len && i < 6; ++i) {
                tac_value *arg;

                arg = call->args.data[i];

                emit_load_value(stream, intervals, strings, arg, "r10");
                emit_normalize(stream, "r10", arg->ty);

                (void)fprintf(stream,
                              "        mov %s, r10\n",
                              integer_argument_registers[i]);
        }

        /*
         * TODO:
         * SysV requires AL to hold the number of vector registers used for
         * a variadic call. TAC currently has no floating point values.
         */
        fprintf(stream, "        xor eax, eax\n");
        fprintf(stream, "        call ");
        dump_function_name(stream, call->callee);
        fprintf(stream, "\n");

        if (stack_bytes != 0)
                fprintf(stream, "        add rsp, %zu\n", stack_bytes);

        if (call->dst) {
                emit_normalize(stream, "rax", call->dst->ty);
                emit_store_value(stream, intervals, call->dst, "rax");
        }
}

static void
emit_instruction(FILE                    *stream,
                 const live_interval_ar  *intervals,
                 const string_literal_ar *strings,
                 const tac_instruction   *instruction)
{
        switch (instruction->k) {
        case TAC_INSTRUCTION_COPY:
                emit_load_value(stream,
                                intervals,
                                strings,
                                instruction->copy.src,
                                "r10");
                emit_normalize(stream, "r10", instruction->copy.dst->ty);
                emit_store_value(stream,
                                 intervals,
                                 instruction->copy.dst,
                                 "r10");
                return;

        case TAC_INSTRUCTION_BINARY:
                emit_binary(stream,
                            intervals,
                            strings,
                            &instruction->binary);
                return;

        case TAC_INSTRUCTION_CALL:
                emit_call(stream,
                          intervals,
                          strings,
                          &instruction->call);
                return;
        case TAC_INSTRUCTION_ADDRESS:
                emit_address_of_local(stream,
                                      intervals,
                                      instruction->address.src,
                                      "r10");
                emit_store_value(stream,
                                 intervals,
                                 instruction->address.dst,
                                 "r10");
                return;
        case TAC_INSTRUCTION_LOAD:
                emit_load_value(stream,
                                intervals,
                                strings,
                                instruction->load.address,
                                "r10");
                emit_load_indirect(stream,
                                   instruction->load.dst->ty,
                                   "r10",
                                   "r11");
                emit_store_value(stream,
                                 intervals,
                                 instruction->load.dst,
                                 "r11");
                return;
        case TAC_INSTRUCTION_STORE:
                emit_load_value(stream,
                                intervals,
                                strings,
                                instruction->store.address,
                                "r10");
                emit_load_value(stream,
                                intervals,
                                strings,
                                instruction->store.src,
                                "r11");
                emit_normalize(stream, "r11", instruction->store.src->ty);
                emit_store_indirect(stream,
                                    instruction->store.src->ty,
                                    "r10",
                                    "r11");
                return;
        }

        assert(!"unknown TAC instruction kind");
}

static void
emit_terminator(FILE                    *stream,
                const live_interval_ar  *intervals,
                const string_literal_ar *strings,
                const tac_terminator    *terminator)
{
        switch (terminator->k) {
        case TAC_TERMINATOR_JUMP:
                fprintf(stream,
                        "        jmp .Lblock.%zu\n",
                        terminator->jump.target->id);
                return;

        case TAC_TERMINATOR_BRANCH:
                emit_load_value(stream,
                                intervals,
                                strings,
                                terminator->branch.cond,
                                "r10");
                fprintf(stream, "        test r10, r10\n");
                fprintf(stream,
                        "        jnz .Lblock.%zu\n",
                        terminator->branch.then->id);
                fprintf(stream,
                        "        jmp .Lblock.%zu\n",
                        terminator->branch.else_->id);
                return;

        case TAC_TERMINATOR_RETURN:
                if (terminator->return_.value) {
                        emit_load_value(stream,
                                        intervals,
                                        strings,
                                        terminator->return_.value,
                                        "rax");
                        emit_normalize(stream,
                                       "rax",
                                       terminator->return_.value->ty);
                }

                fprintf(stream, "        jmp .Lreturn\n");
                return;

        case TAC_TERMINATOR_UNREACHABLE:
                fprintf(stream, "        ud2\n");
                return;
        }

        assert(!"unknown TAC terminator kind");
}

static void
emit_function(FILE                    *stream,
              const tac_function      *function,
              const string_literal_ar *strings)
{
        live_interval_ar intervals;
        size_t spill_slot_count;
        size_t stack_frame_size;
        int is_process_entry;

        intervals = build_intervals(function);
        spill_slot_count = linear_scan_allocate(&intervals);
        stack_frame_size = frame_size(spill_slot_count);
        is_process_entry = function->name.len == strlen("_start")
                && !memcmp(function->name.s, "_start", strlen("_start"));

        fprintf(stream, "global ");
        dump_sv(stream, function->name);
        fprintf(stream, "\n");
        dump_sv(stream, function->name);
        fprintf(stream, ":\n");

        fprintf(stream, "        push rbp\n");
        fprintf(stream, "        mov rbp, rsp\n");
        fprintf(stream, "        push rbx\n");
        fprintf(stream, "        push r12\n");
        fprintf(stream, "        push r13\n");
        fprintf(stream, "        push r14\n");
        fprintf(stream, "        push r15\n");
        fprintf(stream, "        sub rsp, %zu\n", stack_frame_size);

        for (size_t i = 0; i < function->params.len; ++i) {
                tac_value *param;

                param = function->params.data[i];

                if (i < 6) {
                        fprintf(stream,
                                "        mov r10, %s\n",
                                integer_argument_registers[i]);
                        emit_normalize(stream, "r10", param->ty);
                        emit_store_value(stream, &intervals, param, "r10");
                } else {
                        fprintf(stream,
                                "        mov r10, qword [rbp+%zu]\n",
                                16+(i-6)*8);
                        emit_normalize(stream, "r10", param->ty);
                        emit_store_value(stream, &intervals, param, "r10");
                }
        }

        for (size_t i = 0; i < function->blocks.len; ++i) {
                const tac_block *block;

                block = function->blocks.data[i];

                fprintf(stream, ".Lblock.%zu:\n", block->id);

                for (size_t j = 0; j < block->instructions.len; ++j)
                        emit_instruction(stream,
                                         &intervals,
                                         strings,
                                         &block->instructions.data[j]);

                emit_terminator(stream,
                                &intervals,
                                strings,
                                &block->terminator);
        }

        fprintf(stream, ".Lreturn:\n");
        fprintf(stream, "        add rsp, %zu\n", stack_frame_size);
        fprintf(stream, "        pop r15\n");
        fprintf(stream, "        pop r14\n");
        fprintf(stream, "        pop r13\n");
        fprintf(stream, "        pop r12\n");
        fprintf(stream, "        pop rbx\n");
        fprintf(stream, "        pop rbp\n");
        if (is_process_entry) {
                fprintf(stream, "        mov edi, eax\n");
                fprintf(stream, "        mov eax, 60\n");
                fprintf(stream, "        syscall\n\n");
        } else {
                fprintf(stream, "        ret\n\n");
        }

        array_free(intervals);
}

static int
program_defines_function(const tac_program *program,
                         sv                 name)
{
        for (size_t i = 0; i < program->functions.len; ++i) {
                const tac_function *function;

                function = program->functions.data[i];

                if (function->name.len == name.len
                    && !memcmp(function->name.s, name.s, name.len))
                        return 1;
        }

        return 0;
}

static void
collect_string(string_literal_ar *strings,
               tac_value         *value)
{
        if (!value || value->k != TAC_VALUE_STRING)
                return;

        for (size_t i = 0; i < strings->len; ++i) {
                if (strings->data[i].value == value)
                        return;
        }

        array_append(*strings, ((string_literal) {
                .value = value,
                .id = strings->len,
        }));
}

static void
collect_instruction_strings(string_literal_ar     *strings,
                            const tac_instruction *instruction)
{
        switch (instruction->k) {
        case TAC_INSTRUCTION_COPY:
                collect_string(strings, instruction->copy.src);
                return;

        case TAC_INSTRUCTION_BINARY:
                collect_string(strings, instruction->binary.lhs);
                collect_string(strings, instruction->binary.rhs);
                return;

        case TAC_INSTRUCTION_CALL:
                for (size_t i = 0; i < instruction->call.args.len; ++i)
                        collect_string(strings, instruction->call.args.data[i]);
                return;
        case TAC_INSTRUCTION_ADDRESS:
                collect_string(strings, instruction->address.dst);
                collect_string(strings, instruction->address.src);
                return;
        case TAC_INSTRUCTION_LOAD:
                collect_string(strings, instruction->load.address);
                collect_string(strings, instruction->load.dst);
                return;
        case TAC_INSTRUCTION_STORE:
                collect_string(strings, instruction->store.address);
                collect_string(strings, instruction->store.src);
                return;
        }

        assert(!"unknown TAC instruction kind");
}

static string_literal_ar
collect_strings(const tac_program *program)
{
        string_literal_ar strings;

        strings = array_empty_explicit(string_literal_ar);

        for (size_t i = 0; i < program->functions.len; ++i) {
                const tac_function *function;

                function = program->functions.data[i];

                for (size_t j = 0; j < function->blocks.len; ++j) {
                        const tac_block *block;

                        block = function->blocks.data[j];

                        for (size_t k = 0; k < block->instructions.len; ++k)
                                collect_instruction_strings(
                                        &strings,
                                        &block->instructions.data[k]);

                        if (block->terminator.k == TAC_TERMINATOR_BRANCH)
                                collect_string(&strings,
                                               block->terminator.branch.cond);
                        else if (block->terminator.k == TAC_TERMINATOR_RETURN)
                                collect_string(&strings,
                                                block->terminator.return_.value);
                }
        }

        return strings;
}

static void
emit_externs(FILE               *stream,
             const tac_program  *program)
{
        for (size_t i = 0; i < program->functions.len; ++i) {
                const tac_function *function;

                function = program->functions.data[i];

                for (size_t j = 0; j < function->blocks.len; ++j) {
                        const tac_block *block;

                        block = function->blocks.data[j];

                        for (size_t k = 0; k < block->instructions.len; ++k) {
                                const tac_instruction *instruction;
                                tac_value *callee;

                                instruction = &block->instructions.data[k];

                                if (instruction->k != TAC_INSTRUCTION_CALL)
                                        continue;

                                callee = instruction->call.callee;

                                if (callee->k != TAC_VALUE_FUNCTION
                                    || program_defines_function(program,
                                                                callee->name))
                                        continue;

                                for (size_t l = 0; l < i; ++l) {
                                        /*
                                         * A repeated extern declaration is
                                         * accepted by NASM, so no extra
                                         * bookkeeping is needed here.
                                         */
                                        (void)l;
                                }

                                (void)fprintf(stream, "extern ");
                                dump_function_name(stream, callee);
                                (void)fprintf(stream, "\n");
                        }
                }
        }
}

static void
emit_strings(FILE                    *stream,
             const string_literal_ar *strings)
{
        if (strings->len == 0)
                return;

        (void)fprintf(stream, "section .rodata\n");

        for (size_t i = 0; i < strings->len; ++i) {
                const string_literal *string;

                string = &strings->data[i];

                (void)fprintf(stream, "Lstring.%zu: db ", string->id);

                for (size_t j = 0; j < string->value->name.len; ++j)
                        (void)fprintf(stream,
                                      "%u, ",
                                      (unsigned char)string->value->name.s[j]);

                (void)fprintf(stream, "0\n");
        }

        (void)fprintf(stream, "\n");
}

int
codegen(const tac_program  *program,
        compilation_target  target,
        FILE               *stream)
{
        string_literal_ar strings;

        if (!program || !stream)
                return 1;

        if (target != COMPILATION_TARGET_X86_64_SYSV_NASM)
                return 1;

        strings = collect_strings(program);

        (void)fprintf(stream, "default rel\n\n");
        emit_externs(stream, program);
        (void)fprintf(stream, "\n");
        emit_strings(stream, &strings);
        (void)fprintf(stream, "section .text\n\n");

        for (size_t i = 0; i < program->functions.len; ++i)
                emit_function(stream, program->functions.data[i], &strings);

        if (g_config.flags & FLAG_LC) {
                fprintf(stream, "section .note.GNU-stack\n");
        }

        array_free(strings);

        return ferror(stream) ? 1 : 0;
}

#include "codegen.h"
#include "tac.h"
#include "array.h"

#include <stddef.h>
#include <assert.h>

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

static void
linear_scan_allocate(live_interval_ar *intervals)
{
        live_interval_ar active;
        const char *free_registers[5];
        size_t free_count;
        size_t next_stack_slot;

        active = array_empty_explicit(live_interval_ar);
        free_count = 5;
        next_stack_slot = 0;

        for (size_t i = 0; i < free_count; ++i)
                free_registers[i] = allocatable_registers[i];

        // intervals must already be sorted by increasing start
        for (size_t i = 0; i < intervals->len; ++i) {
                live_interval *current;

                current = &intervals->data[i];

                expire_old_intervals(&active, current->start, free_registers, &free_count);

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
}

static size_t
frame_size(size_t spill_slot_count)
{
        size_t bytes;

        bytes = spill_slot_count*8;

        bytes = (bytes+15) & ~(size_t)15;
        return bytes+8;
}

int
codegen(const tac_program  *program,
        compilation_target  target,
        FILE               *stream)
{
        return 1;
}

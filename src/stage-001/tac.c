#include "tac.h"
#include "arena.h"
#include "array.h"
#include "grammar.h"
#include "semantic.h"
#include "types.h"

#include <assert.h>
#include <inttypes.h>
#include <string.h>
#include <stdlib.h>

typedef struct {
        binding *bind;
        tac_value *value;
} local;

ARRAY_DEFINE(local, local_ar);

typedef struct {
        tac_program *program;
        tac_function *function;
        tac_block *current;
        local_ar locals;
        tac_blockp_ar break_targets;
        size_t next_value_id;
        size_t next_block_id;
} tac_builder;

static tac_value *
value_alloc(tac_builder    *builder,
            tac_value_kind  k,
            sv              name,
            type           *ty)
{
        tac_value *value;

        value = (tac_value *)arena_alloc(&builder->program->a,
                                         sizeof(*value));
        value->k = k;
        value->id = builder->next_value_id++;
        value->name = name;
        value->ty = ty;
        value->integer = 0;

        return value;
}

static tac_value *
integer_alloc(tac_builder *builder,
              expr        *expression,
              int64_t      integer)
{
        tac_value *value;

        value = value_alloc(builder, TAC_VALUE_INTEGER, (sv) {0}, expression->ty);
        value->integer = integer;

        return value;
}

static tac_value *
string_alloc(tac_builder *builder,
             expr        *expression,
             const token *t)
{
        return value_alloc(builder, TAC_VALUE_STRING, t->lx, expression->ty);
}

static tac_block *
block_alloc(tac_builder *builder)
{
        tac_block *block;

        block = (tac_block *)arena_alloc(&builder->program->a,
                                         sizeof(*block));
        block->id = builder->next_block_id++;
        block->instructions = array_empty_explicit(tac_instruction_ar);
        block->terminated = 0;

        array_append(builder->function->blocks, block);

        return block;
}

static void
activate_block(tac_builder *builder,
               tac_block   *block)
{
        assert(!block->terminated);
        builder->current = block;
}

static void
emit_instruction(tac_builder     *builder,
                 tac_instruction  instruction)
{
        assert(builder->current != NULL);
        assert(!builder->current->terminated);

        array_append(builder->current->instructions, instruction);
}

static void
emit_copy(tac_builder *builder,
          tac_value   *dst,
          tac_value   *src)
{
        tac_instruction instruction;

        instruction.k = TAC_INSTRUCTION_COPY;
        instruction.copy.dst = dst;
        instruction.copy.src = src;

        emit_instruction(builder, instruction);
}

static tac_value *
emit_binary(tac_builder     *builder,
            tac_binary_kind  k,
            tac_value       *lhs,
            tac_value       *rhs,
            type            *result_ty)
{
        tac_instruction instruction;
        tac_value *result;

        result = value_alloc(builder, TAC_VALUE_TEMP, (sv) {0}, result_ty);

        instruction.k = TAC_INSTRUCTION_BINARY;
        instruction.binary.dst = result;
        instruction.binary.k = k;
        instruction.binary.lhs = lhs;
        instruction.binary.rhs = rhs;

        emit_instruction(builder, instruction);

        return result;
}

static tac_value *
emit_call(tac_builder   *builder,
          tac_value     *callee,
          tac_valuep_ar  args,
          int            returns_value,
          type          *result_ty)
{
        tac_instruction instruction;
        tac_value *result;

        result = returns_value
                ? value_alloc(builder, TAC_VALUE_TEMP, (sv) {0}, result_ty)
                : NULL;

        instruction.k = TAC_INSTRUCTION_CALL;
        instruction.call.dst = result;
        instruction.call.callee = callee;
        instruction.call.args = args;

        emit_instruction(builder, instruction);

        return result;
}

static tac_value *
emit_address(tac_builder *builder,
             tac_value   *src,
             type        *result_ty)
{
        tac_instruction instruction;
        tac_value *result;

        assert(src->k == TAC_VALUE_LOCAL);

        result = value_alloc(builder, TAC_VALUE_TEMP, (sv) {0}, result_ty);

        instruction.k = TAC_INSTRUCTION_ADDRESS;
        instruction.address.dst = result;
        instruction.address.src = src;

        emit_instruction(builder, instruction);

        return result;
}

static tac_value *
emit_load(tac_builder *builder,
          tac_value   *address,
          type        *result_ty)
{
        tac_instruction instruction;
        tac_value *result;

        result = value_alloc(builder, TAC_VALUE_TEMP, (sv) {0}, result_ty);

        instruction.k = TAC_INSTRUCTION_LOAD;
        instruction.load.dst = result;
        instruction.load.address = address;

        emit_instruction(builder, instruction);

        return result;
}

static void
emit_store(tac_builder *builder,
           tac_value   *address,
           tac_value   *src)
{
        tac_instruction instruction;

        instruction.k = TAC_INSTRUCTION_STORE;
        instruction.store.address = address;
        instruction.store.src = src;

        emit_instruction(builder, instruction);
}

static void
terminate(tac_builder    *builder,
          tac_terminator  terminator)
{
        assert(builder->current != NULL);
        assert(!builder->current->terminated);

        builder->current->terminator = terminator;
        builder->current->terminated = 1;
        builder->current = NULL;
}

static void
terminate_jump(tac_builder *builder,
               tac_block   *target)
{
        tac_terminator terminator;

        terminator.k = TAC_TERMINATOR_JUMP;
        terminator.jump.target = target;

        terminate(builder, terminator);
}

static void
terminate_branch(tac_builder *builder,
                 tac_value *cond,
                 tac_block *then,
                 tac_block *else_)
{
        tac_terminator terminator;

        terminator.k = TAC_TERMINATOR_BRANCH;
        terminator.branch.cond = cond;
        terminator.branch.then = then;
        terminator.branch.else_ = else_;

        terminate(builder, terminator);
}

static void
terminate_return(tac_builder *builder,
                 tac_value   *value)
{
        tac_terminator terminator;

        terminator.k = TAC_TERMINATOR_RETURN;
        terminator.return_.value = value;

        terminate(builder, terminator);
}

static void
terminate_unreachable(tac_builder *builder)
{
        tac_terminator terminator;

        terminator.k = TAC_TERMINATOR_UNREACHABLE;

        terminate(builder, terminator);
}

static tac_value *
local_lookup(tac_builder *builder,
             binding     *bind)
{
        for (size_t i = 0; i < builder->locals.len; ++i) {
                if (builder->locals.data[i].bind == bind)
                        return builder->locals.data[i].value;
        }

        assert(!"missing TAC local for semantic binding");
        return NULL;
}

static tac_value *
local_declare(tac_builder *builder,
              binding     *bind)
{
        tac_value *value;
        local entry;

        assert(bind != NULL);

        value = value_alloc(builder, TAC_VALUE_LOCAL, bind->id->lx, bind->ty);
        entry.bind = bind;
        entry.value = value;

        array_append(builder->locals, entry);

        return value;
}

static tac_binary_kind
binary_kind(token_kind k)
{
        switch (k) {
        case TOKEN_KIND_PLUS:
                return TAC_BINARY_ADD;
        case TOKEN_KIND_MINUS:
                return TAC_BINARY_SUB;
        case TOKEN_KIND_ASTERISK:
                return TAC_BINARY_MUL;
        case TOKEN_KIND_FSLASH:
                return TAC_BINARY_DIV;
        case TOKEN_KIND_PERCENT:
                return TAC_BINARY_REM;
        case TOKEN_KIND_AMPERSAND:
                return TAC_BINARY_BIT_AND;
        case TOKEN_KIND_PIPE:
                return TAC_BINARY_BIT_OR;
        case TOKEN_KIND_DOUBLE_EQUALS:
                return TAC_BINARY_EQ;
        case TOKEN_KIND_BANG_EQUALS:
                return TAC_BINARY_NE;
        case TOKEN_KIND_LESSTHAN:
                return TAC_BINARY_LT;
        case TOKEN_KIND_LESSTHAN_EQUALS:
                return TAC_BINARY_LE;
        case TOKEN_KIND_GREATERTHAN:
                return TAC_BINARY_GT;
        case TOKEN_KIND_GREATERTHAN_EQUALS:
                return TAC_BINARY_GE;
        default:
                assert(!"unsupported binary operator in TAC");
                return TAC_BINARY_ADD;
        }
}

static int
is_assignment(token_kind k)
{
        return k == TOKEN_KIND_EQUALS
                || k == TOKEN_KIND_PLUS_EQUALS
                || k == TOKEN_KIND_MINUS_EQUALS
                || k == TOKEN_KIND_ASTERISK_EQUALS
                || k == TOKEN_KIND_FSLASH_EQUALS
                || k == TOKEN_KIND_PERCENT_EQUALS
                || k == TOKEN_KIND_AMPERSAND_EQUALS
                || k == TOKEN_KIND_PIPE_EQUALS;
}

static tac_binary_kind
compound_assignment_kind(token_kind k)
{
        switch (k) {
        case TOKEN_KIND_PLUS_EQUALS:
                return TAC_BINARY_ADD;
        case TOKEN_KIND_MINUS_EQUALS:
                return TAC_BINARY_SUB;
        case TOKEN_KIND_ASTERISK_EQUALS:
                return TAC_BINARY_MUL;
        case TOKEN_KIND_FSLASH_EQUALS:
                return TAC_BINARY_DIV;
        case TOKEN_KIND_PERCENT_EQUALS:
                return TAC_BINARY_REM;
        case TOKEN_KIND_AMPERSAND_EQUALS:
                return TAC_BINARY_BIT_AND;
        case TOKEN_KIND_PIPE_EQUALS:
                return TAC_BINARY_BIT_OR;
        default:
                assert(!"not a compound assignment");
                return TAC_BINARY_ADD;
        }
}

static tac_value *lower_expr(tac_builder *builder, expr *expression);
static void lower_stmt(tac_builder *builder, stmt *statement);

static tac_value *
lower_identifier(tac_builder *builder,
                 expr_identifier *expression)
{
        assert(expression->bind != NULL);

        switch (expression->bind->k) {
        case BINDING_KIND_VARIABLE:
        case BINDING_KIND_PARAMETER:
                return local_lookup(builder, expression->bind);
        case BINDING_KIND_PROCEDURE:
                return value_alloc(builder,
                                   TAC_VALUE_FUNCTION,
                                   expression->bind->id->lx,
                                   expression->base.ty);
        case BINDING_KIND_TYPE:
                assert(!"a type cannot occur in TAC value position");
                return NULL;
        }

        assert(!"unknown binding kind");
        return NULL;
}

static tac_value *
lower_lvalue_address(tac_builder *builder,
                     expr        *expression)
{
        switch (expression->k) {
        case EXPR_KIND_IDENTIFIER:
                return emit_address(builder,
                                    lower_identifier(builder, (expr_identifier *)expression),
                                    (type *)type_ptr_alloc(expression->ty, &builder->program->a));
        case EXPR_KIND_DEREF:
                return lower_expr(builder, ((expr_deref *)expression)->rhs);
        case EXPR_KIND_INDEX: {
                expr_index *index;
                type *element_ty;
                type *address_ty;
                tac_value *base;
                tac_value *offset;

                index = (expr_index *)expression;
                element_ty = expression->ty;
                address_ty = (type *)type_ptr_alloc(element_ty, &builder->program->a);

                if (index->lhs->ty->k == TYPE_KIND_ARRAY) {
                        base = lower_lvalue_address(builder, index->lhs);
                } else {
                        assert(index->lhs->ty->k == TYPE_KIND_PTR);
                        base = lower_expr(builder, index->lhs);
                }

                offset = lower_expr(builder, index->idx);

                return emit_binary(builder, TAC_BINARY_ADD, base, offset, address_ty);
        }
        case EXPR_KIND_MEMBER:
                assert(!"member lvalue lowering is not yet implemented");
                return NULL;
        default:
                assert(!"invalid lvalue reached TAC lowering");
                return NULL;
        }
}

static tac_value *
lower_assignment(tac_builder *builder,
                 expr_binary *expression)
{
        tac_value *address;
        tac_value *src;

        address = lower_lvalue_address(builder, expression->lhs);
        src = lower_expr(builder, expression->rhs);

        if (expression->op->k != TOKEN_KIND_EQUALS) {
                tac_value *old;

                old = emit_load(builder, address, expression->lhs->ty);
                src = emit_binary(builder,
                                  compound_assignment_kind(expression->op->k),
                                  old,
                                  src,
                                  expression->base.ty);
        }

        emit_store(builder, address, src);

        return src;
}

static void
lower_initialize(tac_builder *builder,
                 tac_value   *address,
                 type        *ty,
                 expr        *expression)
{
        if (ty->k == TYPE_KIND_ARRAY) {
                type_array *array_ty;
                expr_array_literal *literal;

                array_ty = (type_array *)ty;
                literal = (expr_array_literal *)expression;

                assert(expression->k == EXPR_KIND_ARRAY_LITERAL);
                assert(literal->exprs.len == array_ty->len);

                for (size_t i = 0; i < array_ty->len; ++i) {
                        tac_value *index;
                        type *element_address_ty;
                        tac_value *element_address;

                        index = integer_alloc(builder, literal->exprs.data[i], (int64_t)i);
                        element_address_ty = (type *)type_ptr_alloc(array_ty->of, &builder->program->a);
                        element_address = emit_binary(builder, TAC_BINARY_ADD, address, index, element_address_ty);

                        lower_initialize(builder, element_address, array_ty->of, literal->exprs.data[i]);
                }

                return;
        }

        emit_store(builder, address, lower_expr(builder, expression));
}

static tac_value *
lower_expr(tac_builder *builder,
           expr        *expression)
{
        switch (expression->k) {
        case EXPR_KIND_INTEGER_LITERAL: {
                expr_integer *integer;

                integer = (expr_integer *)expression;
                return integer_alloc(builder, expression, strtoll(sv_view(integer->i->lx),
                                                                NULL,
                                                                10));
        }
        case EXPR_KIND_STRING_LITERAL:
                return string_alloc(builder, expression, ((expr_string *)expression)->s);
        case EXPR_KIND_IDENTIFIER:
                return lower_identifier(builder, (expr_identifier *)expression);
        case EXPR_KIND_BINARY: {
                expr_binary *binary;
                tac_value *lhs;
                tac_value *rhs;

                binary = (expr_binary *)expression;

                if (is_assignment(binary->op->k))
                        return lower_assignment(builder, binary);

                lhs = lower_expr(builder, binary->lhs);
                rhs = lower_expr(builder, binary->rhs);

                return emit_binary(builder, binary_kind(binary->op->k), lhs, rhs, binary->base.ty);
        }
        case EXPR_KIND_CALL: {
                expr_call *call;
                tac_value *callee;
                tac_valuep_ar args;
                int returns_value;

                call = (expr_call *)expression;
                callee = lower_expr(builder, call->lhs);
                args = array_empty_explicit(tac_valuep_ar);

                for (size_t i = 0; i < call->exprs.len; ++i)
                        array_append(args, lower_expr(builder, call->exprs.data[i]));

                returns_value = expression->ty->k != TYPE_KIND_VOID;

                return emit_call(builder, callee, args, returns_value, expression->ty);
        }
        case EXPR_KIND_DEREF: {
                expr_deref *deref;

                deref = (expr_deref *)expression;
                return emit_load(builder, lower_expr(builder, deref->rhs), expression->ty);
        }
        case EXPR_KIND_ADDRESS:
                return lower_lvalue_address(builder, ((expr_address *)expression)->rhs);
        case EXPR_KIND_INDEX:
                return emit_load(builder,
                                 lower_lvalue_address(builder, expression),
                                 expression->ty);
        case EXPR_KIND_STRUCT_LITERAL:
        case EXPR_KIND_MEMBER:
        case EXPR_KIND_ARRAY_LITERAL:
        case EXPR_KIND_CAST:
        case EXPR_KIND_NULL:
        case EXPR_KIND_SIZEOF:
                assert(!"expression kidn is not implemented in initial TAC");
                return NULL;
        }

        assert(!"unknown expression kind");
        return NULL;
}

static void
lower_stmt_list(tac_builder *builder,
                stmtp_ar     statements)
{
        for (size_t i = 0; i < statements.len && builder->current; ++i)
                lower_stmt(builder, statements.data[i]);
}

static void
lower_if(tac_builder *builder,
         stmt_if     *statement)
{
        tac_value *cond;
        tac_block *then;
        tac_block *else_;
        tac_block *join;

        cond = lower_expr(builder, statement->e);
        then = block_alloc(builder);
        else_ = block_alloc(builder);
        join = block_alloc(builder);

        terminate_branch(builder, cond, then, else_);

        activate_block(builder, then);
        lower_stmt(builder, statement->then);
        if (builder->current)
                terminate_jump(builder, join);

        activate_block(builder, else_);
        if (statement->else_)
                lower_stmt(builder, statement->else_);
        if (builder->current)
                terminate_jump(builder, join);

        /*
         * If both arms terminate, this is unreachable. It remains a
         * well-formed terminated block and may be removed by a CFG cleanup
         * pass later...
         */
        activate_block(builder, join);
        if (then->terminated
            && then->terminator.k == TAC_TERMINATOR_RETURN
            && else_->terminated
            && else_->terminator.k == TAC_TERMINATOR_RETURN) {
                terminate_unreachable(builder);
        }
}

static void
lower_while(tac_builder *builder,
            stmt_while  *statement)
{
        tac_block *condition;
        tac_block *body;
        tac_block *end;
        tac_value *cond;

        condition = block_alloc(builder);
        body = block_alloc(builder);
        end = block_alloc(builder);

        terminate_jump(builder, condition);

        activate_block(builder, condition);
        cond = lower_expr(builder, statement->e);
        terminate_branch(builder, cond, body, end);

        array_append(builder->break_targets, end);

        activate_block(builder, body);
        lower_stmt(builder, statement->body);
        if (builder->current)
                terminate_jump(builder, condition);

        --builder->break_targets.len;
        activate_block(builder, end);
}

static void
lower_for(tac_builder *builder,
          stmt_for    *statement)
{
        tac_block *condition;
        tac_block *body;
        tac_block *after;
        tac_block *end;
        tac_value *cond;

        if (statement->init)
                lower_stmt(builder, statement->init);

        if (!builder->current)
                return;

        condition = block_alloc(builder);
        body = block_alloc(builder);
        after = block_alloc(builder);
        end = block_alloc(builder);

        terminate_jump(builder, condition);

        activate_block(builder, condition);
        if (statement->cond) {
                cond = lower_expr(builder, statement->cond);
                terminate_branch(builder, cond, body, end);
        } else {
                terminate_jump(builder, body);
        }

        array_append(builder->break_targets, end);

        activate_block(builder, body);
        lower_stmt(builder, statement->body);
        if (builder->current)
                terminate_jump(builder, after);

        activate_block(builder, after);
        if (statement->after)
                (void)lower_expr(builder, statement->after);
        if (builder->current)
                terminate_jump(builder, condition);

        --builder->break_targets.len;
        activate_block(builder, end);
}

static void
lower_stmt(tac_builder *builder,
           stmt        *statement)
{
        assert(builder->current != NULL);

        switch (statement->k) {
        case STMT_KIND_EXPR:
                (void)lower_expr(builder, ((stmt_expr *)statement)->e);
                return;
        case STMT_KIND_LET: {
                stmt_let *let;
                tac_value *local_;

                let = (stmt_let *)statement;
                local_ = local_declare(builder, let->bind);

                if (let->e) {
                        tac_value *address;
                        type *address_ty;

                        address_ty = (type *)type_ptr_alloc(let->ty, &builder->program->a);
                        address = emit_address(builder, local_, address_ty);

                        lower_initialize(builder, address, let->ty, let->e);
                }
                else
                        emit_copy(builder, local_, lower_expr(builder, let->e));

                return;
        }
        case STMT_KIND_BLOCK:
                lower_stmt_list(builder, ((stmt_block *)statement)->stmts);
                return;
        case STMT_KIND_IF:
                lower_if(builder, (stmt_if *)statement);
                return;
        case STMT_KIND_WHILE:
                lower_while(builder, (stmt_while *)statement);
                return;
        case STMT_KIND_RETURN: {
                stmt_return *return_;

                return_ = (stmt_return *)statement;
                terminate_return(builder, return_->e ? lower_expr(builder, return_->e) : NULL);

                return;
        }
        case STMT_KIND_BREAK:
                assert(builder->break_targets.len != 0);
                terminate_jump(builder, builder->break_targets.data[builder->break_targets.len-1]);
                return;
        case STMT_KIND_FOR:
                lower_for(builder, (stmt_for *)statement);
                return;

        case STMT_KIND_PROC:
        case STMT_KIND_STRUCT:
        case STMT_KIND_EXIT:
                assert(!"statement is not valid inside a TAC procedure body");
                return;
        }

        assert(!"unknown statement kind");
}

static void
lower_proc(tac_builder *builder,
           stmt_proc   *procedure)
{
        tac_function *function;

        if (!procedure->body)
                return;

        function = (tac_function *)arena_alloc(&builder->program->a, sizeof(*function));
        function->name = procedure->id->lx;
        function->params = array_empty_explicit(tac_valuep_ar);
        function->blocks = array_empty_explicit(tac_blockp_ar);
        function->entry = NULL;

        builder->function = function;
        builder->current = NULL;
        builder->locals = array_empty_explicit(local_ar);
        builder->break_targets = array_empty_explicit(tac_blockp_ar);
        builder->next_value_id = 0;
        builder->next_block_id = 0;

        array_append(builder->program->functions, function);

        function->entry = block_alloc(builder);
        activate_block(builder, function->entry);

        for (size_t i = 0; i < procedure->params.len; ++i) {
                tac_value *param;

                param = local_declare(builder, procedure->params.data[i].bind);
                array_append(function->params, param);
        }

        lower_stmt_list(builder, procedure->body->stmts);

        if (builder->current) {
                if (procedure->ty->k == TYPE_KIND_VOID)
                        terminate_return(builder, NULL);
                else
                        terminate_unreachable(builder);
        }

        array_free(builder->locals);
        array_free(builder->break_targets);
}

tac_program
tac_compile(semantic_checker *checker)
{
        tac_program program;
        tac_builder builder;

        assert(checker != NULL);
        assert(checker->errors.len == 0);

        program.functions = array_empty_explicit(tac_functionp_ar);
        arena_init(&program.a, ARENA_DEFAULT_BLK_SIZE);

        builder = (tac_builder) {
                .program = &program,
                .function = NULL,
                .current = NULL,
                .locals = array_empty(),
                .break_targets = array_empty(),
                .next_value_id = 0,
                .next_block_id = 0,
        };

        for (size_t i = 0; i < checker->p->stmts.len; ++i) {
                stmt *statement;

                statement = checker->p->stmts.data[i];
                if (statement->k == STMT_KIND_PROC)
                        lower_proc(&builder, (stmt_proc *)statement);
        }

        return program;
}

static void
dump_sv(sv    view,
        FILE *stream)
{
        fprintf(stream, "%.*s", (int)view.len, view.s);
}

static void
dump_value(const tac_value *value,
           FILE            *stream)
{
        assert(value != NULL);

        switch (value->k) {
        case TAC_VALUE_INTEGER:
                fprintf(stream, "%" PRId64, value->integer);
                return;
        case TAC_VALUE_STRING:
                dump_sv(value->name, stream);
                return;
        case TAC_VALUE_LOCAL:
                fprintf(stream, "%%");
                dump_sv(value->name, stream);
                fprintf(stream, ".%zu", value->id);
                return;
        case TAC_VALUE_TEMP:
                fprintf(stream, "%%t%zu", value->id);
                return;
        case TAC_VALUE_FUNCTION:
                fprintf(stream, "@");
                dump_sv(value->name, stream);
                return;
        case TAC_VALUE_VOID:
                fprintf(stream, "void");
                return;
        }

        assert(!"unknown TAC value kind");
}

static const char *
binary_name(tac_binary_kind k)
{
        static const char *const names[] = {
                [TAC_BINARY_ADD] = "add",
                [TAC_BINARY_SUB] = "sub",
                [TAC_BINARY_MUL] = "mul",
                [TAC_BINARY_DIV] = "div",
                [TAC_BINARY_REM] = "rem",
                [TAC_BINARY_BIT_AND] = "and",
                [TAC_BINARY_BIT_OR] = "or",
                [TAC_BINARY_EQ] = "eq",
                [TAC_BINARY_NE] = "ne",
                [TAC_BINARY_LT] = "lt",
                [TAC_BINARY_LE] = "le",
                [TAC_BINARY_GT] = "gt",
                [TAC_BINARY_GE] = "ge",
        };

        assert(k < sizeof(names) / sizeof(names[0]));
        return names[k];
}

static void
dump_instruction(const tac_instruction *instruction,
                 FILE                  *stream)
{
        switch (instruction->k) {
        case TAC_INSTRUCTION_COPY:
                fprintf(stream, "        ");
                dump_value(instruction->copy.dst, stream);
                fprintf(stream, " = copy ");
                dump_value(instruction->copy.src, stream);
                fputc('\n', stream);
                return;

        case TAC_INSTRUCTION_BINARY:
                fprintf(stream, "        ");
                dump_value(instruction->binary.dst, stream);
                fprintf(stream, " = %s ",
                        binary_name(instruction->binary.k));
                dump_value(instruction->binary.lhs, stream);
                fprintf(stream, ", ");
                dump_value(instruction->binary.rhs, stream);
                fputc('\n', stream);
                return;

        case TAC_INSTRUCTION_CALL:
                fprintf(stream, "        ");
                if (instruction->call.dst) {
                        dump_value(instruction->call.dst, stream);
                        fprintf(stream, " = ");
                }

                fprintf(stream, "call ");
                dump_value(instruction->call.callee, stream);
                fputc('(', stream);

                for (size_t i = 0; i < instruction->call.args.len; ++i) {
                        if (i != 0)
                                fprintf(stream, ", ");
                        dump_value(instruction->call.args.data[i], stream);
                }

                fprintf(stream, ")\n");
                return;
        case TAC_INSTRUCTION_ADDRESS:
                fprintf(stream, "        ");
                dump_value(instruction->address.dst, stream);
                fprintf(stream, " = address ");
                dump_value(instruction->address.src, stream);
                fputc('\n', stream);
                return;

        case TAC_INSTRUCTION_LOAD:
                fprintf(stream, "        ");
                dump_value(instruction->load.dst, stream);
                fprintf(stream, " = load ");
                dump_value(instruction->load.address, stream);
                fputc('\n', stream);
                return;

        case TAC_INSTRUCTION_STORE:
                fprintf(stream, "        store ");
                dump_value(instruction->store.address, stream);
                fprintf(stream, ", ");
                dump_value(instruction->store.src, stream);
                fputc('\n', stream);
                return;
        }

        assert(!"unknown TAC instruction kind");
}

static void
dump_terminator(const tac_terminator *terminator,
                FILE                 *stream)
{
        switch (terminator->k) {
        case TAC_TERMINATOR_JUMP:
                fprintf(stream, "        jump block.%zu\n",
                        terminator->jump.target->id);
                return;

        case TAC_TERMINATOR_BRANCH:
                fprintf(stream, "        branch ");
                dump_value(terminator->branch.cond, stream);
                fprintf(stream, ", block.%zu, block.%zu\n",
                        terminator->branch.then->id,
                        terminator->branch.else_->id);
                return;

        case TAC_TERMINATOR_RETURN:
                fprintf(stream, "        return");
                if (terminator->return_.value) {
                        fputc(' ', stream);
                        dump_value(terminator->return_.value, stream);
                }
                fputc('\n', stream);
                return;

        case TAC_TERMINATOR_UNREACHABLE:
                fprintf(stream, "        unreachable\n");
                return;
        }

        assert(!"unknown TAC terminator kind");
}

void
tac_dump(const tac_program *program,
         FILE              *stream)
{
        for (size_t i = 0; i < program->functions.len; ++i) {
                const tac_function *function;

                function = program->functions.data[i];

                fprintf(stream, "proc @");
                dump_sv(function->name, stream);
                fprintf(stream, "(");

                for (size_t j = 0; j < function->params.len; ++j) {
                        if (j != 0)
                                fprintf(stream, ", ");
                        dump_value(function->params.data[j], stream);
                }
                fprintf(stream, ")\n");

                for (size_t j = 0; j < function->blocks.len; ++j) {
                        const tac_block *block;

                        block = function->blocks.data[j];
                        assert(block->terminated);

                        fprintf(stream, "block.%zu:\n", block->id);

                        for (size_t k = 0; k < block->instructions.len; ++k)
                                dump_instruction(&block->instructions.data[k],
                                                 stream);

                        dump_terminator(&block->terminator, stream);
                }

                fputc('\n', stream);
        }
}

void
tac_destroy(tac_program *program)
{
        for (size_t i = 0; i < program->functions.len; ++i) {
                tac_function *function;

                function = program->functions.data[i];

                for (size_t j = 0; j < function->blocks.len; ++j) {
                        tac_block *block;

                        block = function->blocks.data[j];

                        for (size_t k = 0; k < block->instructions.len; ++k) {
                                tac_instruction *instruction;

                                instruction = &block->instructions.data[k];
                                if (instruction->k == TAC_INSTRUCTION_CALL)
                                        array_free(instruction->call.args);
                        }

                        array_free(block->instructions);
                }

                array_free(function->params);
                array_free(function->blocks);
        }

        array_free(program->functions);
        arena_destroy(&program->a);
}


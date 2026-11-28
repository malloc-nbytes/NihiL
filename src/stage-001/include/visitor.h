#ifndef VISITOR_H_INCLUDED
#define VISITOR_H_INCLUDED

#include "grammar.h"

typedef void *(*visit_expr_integer_sig)(visitor *, expr_integer *);
typedef void *(*visit_expr_string_sig)(visitor *, expr_string *);
typedef void *(*visit_expr_identifier_sig)(visitor *, expr_identifier *);
typedef void *(*visit_expr_binary_sig)(visitor *, expr_binary *);
typedef void *(*visit_expr_call_sig)(visitor *, expr_call *);
typedef void *(*visit_expr_struct_literal_sig)(visitor *, expr_struct_literal *);
typedef void *(*visit_expr_member_sig)(visitor *, expr_member *);
typedef void *(*visit_expr_deref_sig)(visitor *, expr_deref *);
typedef void *(*visit_expr_address_sig)(visitor *, expr_address *);
typedef void *(*visit_expr_array_literal_sig)(visitor *, expr_array_literal *);
typedef void *(*visit_expr_index_sig)(visitor *, expr_index *);
typedef void *(*visit_expr_cast_sig)(visitor *, expr_cast *);
typedef void *(*visit_expr_null_sig)(visitor *, expr_null *);
typedef void *(*visit_expr_sizeof_sig)(visitor *, expr_sizeof *);

typedef void *(*visit_stmt_expr_sig)(visitor *, stmt_expr *);
typedef void *(*visit_stmt_let_sig)(visitor *, stmt_let *);
typedef void *(*visit_stmt_block_sig)(visitor *, stmt_block *);
typedef void *(*visit_stmt_proc_sig)(visitor *, stmt_proc *);
typedef void *(*visit_stmt_if_sig)(visitor *, stmt_if *);
typedef void *(*visit_stmt_while_sig)(visitor *, stmt_while *);
typedef void *(*visit_stmt_return_sig)(visitor *, stmt_return *);
typedef void *(*visit_stmt_struct_sig)(visitor *, stmt_struct *);
typedef void *(*visit_stmt_exit_sig)(visitor *, stmt_exit *);
typedef void *(*visit_stmt_break_sig)(visitor *, stmt_break *);
typedef void *(*visit_stmt_for_sig)(visitor *, stmt_for *);

typedef struct visitor {
        void *context;

        visit_expr_integer_sig visit_expr_integer;
        visit_expr_string_sig visit_expr_string;
        visit_expr_identifier_sig visit_expr_identifier;
        visit_expr_binary_sig visit_expr_binary;
        visit_expr_call_sig visit_expr_call;
        visit_expr_struct_literal_sig visit_expr_struct_literal;
        visit_expr_member_sig visit_expr_member;
        visit_expr_deref_sig visit_expr_deref;
        visit_expr_address_sig visit_expr_address;
        visit_expr_array_literal_sig visit_expr_array_literal;
        visit_expr_index_sig visit_expr_index;
        visit_expr_cast_sig visit_expr_cast;
        visit_expr_null_sig visit_expr_null;
        visit_expr_sizeof_sig visit_expr_sizeof;

        visit_stmt_expr_sig visit_stmt_expr;
        visit_stmt_let_sig visit_stmt_let;
        visit_stmt_block_sig visit_stmt_block;
        visit_stmt_proc_sig visit_stmt_proc;
        visit_stmt_if_sig visit_stmt_if;
        visit_stmt_while_sig visit_stmt_while;
        visit_stmt_return_sig visit_stmt_return;
        visit_stmt_struct_sig visit_stmt_struct;
        visit_stmt_exit_sig visit_stmt_exit;
        visit_stmt_break_sig visit_stmt_break;
        visit_stmt_for_sig visit_stmt_for;
} visitor;

visitor
visitor_create(void                          *context,
               visit_expr_integer_sig         visit_expr_integer,
               visit_expr_string_sig          visit_expr_string,
               visit_expr_identifier_sig      visit_expr_identifier,
               visit_expr_binary_sig          visit_expr_binary,
               visit_expr_call_sig            visit_expr_call,
               visit_expr_struct_literal_sig  visit_expr_struct_literal,
               visit_expr_member_sig          visit_expr_member,
               visit_expr_deref_sig           visit_expr_deref,
               visit_expr_address_sig         visit_expr_address,
               visit_expr_array_literal_sig   visit_expr_array_literal,
               visit_expr_index_sig           visit_expr_index,
               visit_expr_cast_sig            visit_expr_cast,
               visit_expr_null_sig            visit_expr_null,
               visit_expr_sizeof_sig          visit_expr_sizeof,

               visit_stmt_expr_sig            visit_stmt_expr,
               visit_stmt_let_sig             visit_stmt_let,
               visit_stmt_block_sig           visit_stmt_block,
               visit_stmt_proc_sig            visit_stmt_proc,
               visit_stmt_if_sig              visit_stmt_if,
               visit_stmt_while_sig           visit_stmt_while,
               visit_stmt_return_sig          visit_stmt_return,
               visit_stmt_struct_sig          visit_stmt_struct,
               visit_stmt_exit_sig            visit_stmt_exit,
               visit_stmt_break_sig           visit_stmt_break,
               visit_stmt_for_sig             visit_stmt_for);

void *accept_expr_integer(expr *e, visitor *v);
void *accept_expr_string(expr *e, visitor *v);
void *accept_expr_identifier(expr *e, visitor *v);
void *accept_expr_binary(expr *e, visitor *v);
void *accept_expr_call(expr *e, visitor *v);
void *accept_expr_struct_literal(expr *e, visitor *v);
void *accept_expr_member(expr *e, visitor *v);
void *accept_expr_deref(expr *e, visitor *v);
void *accept_expr_address(expr *e, visitor *v);
void *accept_expr_array_literal(expr *e, visitor *v);
void *accept_expr_index(expr *e, visitor *v);
void *accept_expr_cast(expr *e, visitor *v);
void *accept_expr_null(expr *e, visitor *v);
void *accept_expr_sizeof(expr *e, visitor *v);

void *accept_stmt_expr(stmt *s, visitor *v);
void *accept_stmt_let(stmt *s, visitor *v);
void *accept_stmt_block(stmt *s, visitor *v);
void *accept_stmt_proc(stmt *s, visitor *v);
void *accept_stmt_if(stmt *s, visitor *v);
void *accept_stmt_while(stmt *s, visitor *v);
void *accept_stmt_return(stmt *s, visitor *v);
void *accept_stmt_struct(stmt *s, visitor *v);
void *accept_stmt_exit(stmt *s, visitor *v);
void *accept_stmt_break(stmt *s, visitor *v);
void *accept_stmt_for(stmt *s, visitor *v);

#endif // VISITOR_H_INCLUDED

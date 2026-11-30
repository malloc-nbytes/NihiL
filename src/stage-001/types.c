#include "types.h"
#include "lexer.h"
#include "grammar.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

static type_void *g_void = NULL;
static type_i8 *g_i8 = NULL;
static type_i16 *g_i16 = NULL;
static type_i32 *g_i32 = NULL;
static type_i64 *g_i64 = NULL;
static type_u8 *g_u8 = NULL;
static type_u16 *g_u16 = NULL;
static type_u32 *g_u32 = NULL;
static type_u64 *g_u64 = NULL;
static type_size_t *g_size_t = NULL;

void
init_types_translation_unit(void)
{
        g_void = (type_void *)malloc(sizeof(*g_void));
        g_void->base.k = TYPE_KIND_VOID;

        g_i8 = (type_i8 *)malloc(sizeof(*g_i8));
        g_i8->base.k = TYPE_KIND_I8;

        g_i16 = (type_i16 *)malloc(sizeof(*g_i16));
        g_i16->base.k = TYPE_KIND_I16;

        g_i32 = (type_i32 *)malloc(sizeof(*g_i32));
        g_i32->base.k = TYPE_KIND_I32;

        g_i64 = (type_i64 *)malloc(sizeof(*g_i64));
        g_i64->base.k = TYPE_KIND_I64;

        g_u8 = (type_u8 *)malloc(sizeof(*g_u8));
        g_u8->base.k = TYPE_KIND_U8;

        g_u16 = (type_u16 *)malloc(sizeof(*g_u16));
        g_u16->base.k = TYPE_KIND_U16;

        g_u32 = (type_u32 *)malloc(sizeof(*g_u32));
        g_u32->base.k = TYPE_KIND_U32;

        g_u64 = (type_u64 *)malloc(sizeof(*g_u64));
        g_u64->base.k = TYPE_KIND_U64;

        g_size_t = (type_size_t *)malloc(sizeof(*g_size_t));
        g_size_t->base.k = TYPE_KIND_SIZE_T;

        init_target_layout();
}

void
init_target_layout(void)
{
        g_i8->base.size = sizeof(int8_t);
        g_i8->base.align = _Alignof(int8_t);

        g_i16->base.size = sizeof(int16_t);
        g_i16->base.align = _Alignof(int16_t);

        g_i32->base.size = sizeof(int32_t);
        g_i32->base.align = _Alignof(int32_t);

        g_i64->base.size = sizeof(int64_t);
        g_i64->base.align = _Alignof(int64_t);

        g_u8->base.size = sizeof(uint8_t);
        g_u8->base.align = _Alignof(uint8_t);

        g_u16->base.size = sizeof(uint16_t);
        g_u16->base.align = _Alignof(uint16_t);

        g_u32->base.size = sizeof(uint32_t);
        g_u32->base.align = _Alignof(uint32_t);

        g_u64->base.size = sizeof(uint64_t);
        g_u64->base.align = _Alignof(uint64_t);

        g_size_t->base.size = sizeof(size_t);
        g_size_t->base.align = _Alignof(size_t);
}

int
is_type(const char *s)
{
        static const char *kwds[] = TYPES_CPL;

        for (size_t i = 0; kwds[i]; ++i) {
                if (!strcmp(s, kwds[i]))
                        return 1;
        }

        return 0;
}

type_void *
type_void_alloc(void)
{
        return g_void;
}

type_i8 *
type_i8_alloc(void)
{
        return g_i8;
}

type_i16 *
type_i16_alloc(void)
{
        return g_i16;
}

type_i32 *
type_i32_alloc(void)
{
        return g_i32;
}

type_i64 *
type_i64_alloc(void)
{
        return g_i64;
}

type_u8 *
type_u8_alloc(void)
{
        return g_u8;
}

type_u16 *
type_u16_alloc(void)
{
        return g_u16;
}

type_u32 *
type_u32_alloc(void)
{
        return g_u32;
}

type_u64 *
type_u64_alloc(void)
{
        return g_u64;
}

type_size_t *
type_size_t_alloc(void)
{
        return g_size_t;
}

type_ptr *
type_ptr_alloc(type *to, arena *a)
{
        type_ptr *t;

        t = (type_ptr *)arena_alloc(a, sizeof(*t));
        t->to = to;
        t->base.k = TYPE_KIND_PTR;
        t->base.size = sizeof(void *);
        t->base.align = _Alignof(void *);

        return t;
}

type_proc *
type_proc_alloc(type *ty, typep_ar tys, int variadic, arena *a)
{
        type_proc *t;

        t = (type_proc *)arena_alloc(a, sizeof(*t));
        t->ty = ty;
        t->tys = tys;
        t->variadic = variadic;
        t->base.k = TYPE_KIND_PROC;

        return t;
}

type_struct *
type_struct_alloc(stmt_struct *declaration,
                  arena       *a)
{
        type_struct *t;

        t = (type_struct *)arena_alloc(a, sizeof(*t));
        t->declaration = declaration;
        t->layout_state = TYPE_LAYOUT_UNVISITED;
        t->base.k = TYPE_KIND_STRUCT;

        return t;
}

type_named *
type_named_alloc(const token *id,
                 arena       *a)
{
        type_named *t;

        t = (type_named *)arena_alloc(a, sizeof(*t));
        t->id = id;
        t->base.k = TYPE_KIND_NAMED;

        return t;
}

type_never *
type_never_alloc(arena *a)
{
        type_never *t;

        t = (type_never *)arena_alloc(a, sizeof(*t));
        t->base.k = TYPE_KIND_NEVER;

        return t;
}

type_array *
type_array_alloc(type   *of,
                 size_t  len,
                 arena  *a)
{
        type_array *t;

        t = (type_array *)arena_alloc(a, sizeof(*t));
        t->of = of;
        t->len = len;
        t->base.k = TYPE_KIND_ARRAY;

        return t;
}

int
type_compatible(const type *ty0,
                const type *ty1)
{
        // TODO: After implementing type coercion, re-enable this.
        /* if (ty0->k < __TYPE_INTEGERS && ty1->k < __TYPE_INTEGERS) */
        /*         return 1; */

        if (ty0->k != ty1->k)
                return 0;

        if (ty0->k == TYPE_KIND_STRUCT)
                return ty0 == ty1;

        // ty0.k == ty1.k from here

        if (ty0->k == TYPE_KIND_NAMED)
                return ty0 == ty1;

        if (ty0->k == TYPE_KIND_PTR)
                return type_compatible(((const type_ptr *)ty0)->to,
                                       ((const type_ptr *)ty1)->to);

        if (ty0->k == TYPE_KIND_PROC) {
                const type_proc *pty0 = (const type_proc *)ty0;
                const type_proc *pty1 = (const type_proc *)ty1;

                if (pty0->tys.len != pty1->tys.len)
                        return 0;

                for (size_t i = 0; i < pty0->tys.len; ++i) {
                        if (!type_compatible(pty0->tys.data[i], pty1->tys.data[i]))
                                return 0;
                }

                return type_compatible(pty0->ty, pty1->ty);
        }

        if (ty0->k == TYPE_KIND_ARRAY) {
                const type_array *array0;
                const type_array *array1;

                array0 = (const type_array *)ty0;
                array1 = (const type_array *)ty1;

                return array0->len == array1->len
                        && type_compatible(array0->of, array1->of);
        }

        return 1;
}

// TODO: Does not yet support logical/bitwise.
int
type_implements_operator(const type *const ty,
                         int               op)
{
        assert(op < __TOKEN_KIND_LIMIT);

        token_kind k;

        k = (token_kind)op;

        if (k == TOKEN_KIND_PLUS        || k == TOKEN_KIND_PLUS_EQUALS
            || k == TOKEN_KIND_MINUS    || k == TOKEN_KIND_MINUS_EQUALS
            || k == TOKEN_KIND_ASTERISK || k == TOKEN_KIND_ASTERISK_EQUALS
            || k == TOKEN_KIND_FSLASH   || k == TOKEN_KIND_FSLASH_EQUALS
            || k == TOKEN_KIND_PERCENT  || k == TOKEN_KIND_PERCENT_EQUALS) {
                return ty->k < __TYPE_INTEGERS;
        }

        if (k == TOKEN_KIND_LESSTHAN
            || k == TOKEN_KIND_LESSTHAN_EQUALS
            || k == TOKEN_KIND_GREATERTHAN
            || k == TOKEN_KIND_GREATERTHAN_EQUALS
            || k == TOKEN_KIND_DOUBLE_EQUALS
            || k == TOKEN_KIND_BANG_EQUALS) {
                return ty->k < __TYPE_INTEGERS;
        }

        if (k == TOKEN_KIND_EQUALS)
                return 1;

        return 0;
}

str
type_to_str(const type *const ty)
{
        switch (ty->k) {
        case TYPE_KIND_I8:
                return str_from("i8");
        case TYPE_KIND_I16:
                return str_from("i16");
        case TYPE_KIND_I32:
                return str_from("i32");
        case TYPE_KIND_I64:
                return str_from("i64");
        case TYPE_KIND_U8:
                return str_from("u8");
        case TYPE_KIND_U16:
                return str_from("u16");
        case TYPE_KIND_U32:
                return str_from("u32");
        case TYPE_KIND_U64:
                return str_from("u64");
        case TYPE_KIND_SIZE_T:
                return str_from("size_t");
        case TYPE_KIND_VOID:
                return str_from("void");
        case TYPE_KIND_PTR: {
                str pointee;
                str result;

                pointee = type_to_str(((const type_ptr *const)ty)->to);
                result = str_from_fmt("ptr<%s>", pointee.chars);
                str_destroy(&pointee);

                return result;
        }
        case TYPE_KIND_PROC: {
                str res;
                const type_proc *pty;
                str params;
                str rty;

                pty = (const type_proc *)ty;
                params = str_create();

                for (size_t i = 0; i < pty->tys.len; ++i) {
                        if (i != 0)
                                str_concat(&params, ", ");
                        str paramstr = type_to_str(pty->tys.data[i]);
                        str_concat(&params, paramstr.chars);
                        str_destroy(&paramstr);
                }

                if (pty->tys.len == 0)
                        str_concat(&params, "void");

                rty = type_to_str(pty->ty);

                res = str_from_fmt("procedure(%s): %s", params.chars, rty.chars);
                str_destroy(&params);
                str_destroy(&rty);

                return res;
        }
        case TYPE_KIND_STRUCT:
                return str_from(sv_view(((const type_struct *)ty)->declaration->id->lx));
        case TYPE_KIND_NAMED:
                return str_from(sv_view(((const type_named *)ty)->id->lx));
        case TYPE_KIND_ARRAY: {
                const type_array *array;
                str element_ty;
                str result;

                array = (const type_array *)ty;
                element_ty = type_to_str(array->of);
                result = str_from_fmt("%s[%zu]", element_ty.chars, array->len);
                str_destroy(&element_ty);

                return result;
        }
        default:
                return str_from("<unknown>");
        }
}

#ifndef FLAGS_H_INCLUDED
#define FLAGS_H_INCLUDED

#define FLAG_1HY_HELP 'h'
#define FLAG_1HY_VERBOSE 'v'
#define FLAG_1HY_OUTPUT 'o'

#define FLAG_2HY_HELP "help"
#define FLAG_2HY_VERBOSE "verbose"
#define FLAG_2HY_LC "lc"

typedef enum {
        FLAG_VERBOSE = 1 << 0,
        FLAG_LC = 1 << 1,
} flag_kind;

#endif // FLAGS_H_INCLUDED

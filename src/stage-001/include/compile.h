#ifndef COMPILE_H_INCLUDED
#define COMPILE_H_INCLUDED

int compile_asm(const char *asm_path,
                int         link_c_runtime,
                char       *output_path);

#endif // COMPILE_H_INCLUDED

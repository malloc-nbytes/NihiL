default rel

extern printf

section .rodata
.Lstring.1: db 37, 100, 0

section .text

global main
main:
        push rbp
        mov rbp, rsp
        push rbx
        push r12
        push r13
        push r14
        push r15
        sub rsp, 8
.Lblock.0:
        mov r10, 0
        movsxd r10, r10d
        movsxd r10, r10d
        mov r15, r10
        jmp .Lblock.1
.Lblock.1:
        mov r10, r15
        mov r11, 10
        movsxd r11, r11d
        cmp r10, r11
        setl al
        movzx r10, al
        movsxd r10, r10d
        mov r14, r10
        mov r10, r14
        test r10, r10
        jnz .Lblock.2
        jmp .Lblock.4
.Lblock.2:
        lea r10, [rel .Lstring.1]
        mov rdi, r10
        mov r10, r15
        movsxd r10, r10d
        mov rsi, r10
        xor eax, eax
        call printf
        jmp .Lblock.3
.Lblock.3:
        mov r10, r15
        mov r11, 1
        movsxd r11, r11d
        add r10, r11
        movsxd r10, r10d
        mov r14, r10
        mov r10, r14
        movsxd r10, r10d
        mov r15, r10
        jmp .Lblock.1
.Lblock.4:
        mov rax, 0
        movsxd rax, eax
        movsxd rax, eax
        jmp .Lreturn
.Lreturn:
        add rsp, 8
        pop r15
        pop r14
        pop r13
        pop r12
        pop rbx
        pop rbp
        ret

section .note.GNU-stack

bits 64
extern isr_handler

section .rodata
align 8
global isr_stub_table
isr_stub_table:

%macro STUB_NOERR 1
section .text
%%s:
    push qword 0
    push qword %1
    jmp isr_common
section .rodata
    dq %%s
%endmacro

%macro STUB_ERR 1
section .text
%%s:
    push qword %1
    jmp isr_common
section .rodata
    dq %%s
%endmacro

%assign i 0
%rep 256
%if i == 8 || (i >= 10 && i <= 14) || i == 17 || i == 21 || i == 29 || i == 30
    STUB_ERR i
%else
    STUB_NOERR i
%endif
%assign i i+1
%endrep

section .text
isr_common:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
    mov rdi, rsp                 ; pass the saved register frame
    mov rbx, rsp                 ; preserve frame pointer across the C call
    and rsp, -16                 ; SysV AMD64: align stack before call
    cld
    call isr_handler
    mov rsp, rbx                 ; restore the exact interrupt-frame stack
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    add rsp, 16
    iretq
section .note.GNU-stack noalloc noexec nowrite progbits

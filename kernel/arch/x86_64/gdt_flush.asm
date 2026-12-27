bits 64
section .text
global gdt_flush
gdt_flush:
    lgdt [rdi]
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    push 0x08
    lea rax, [rel .reload]
    push rax
    o64 retf
.reload:
    mov ax, 0x18
    ltr ax
    ret
section .note.GNU-stack noalloc noexec nowrite progbits

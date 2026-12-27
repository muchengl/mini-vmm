# GNU assembler, Intel syntax. Enter in 16-bit real mode with CS = 0.
.intel_syntax noprefix
.code16
.text
.global _start

_start:
    cli
    cld
    xor ax, ax
    mov ds, ax
    mov si, offset message
    mov dx, 0x3f8           # COM1 transmit port

next_byte:
    lodsb                   # Read DS:SI into AL and advance SI
    test al, al
    jz done
    out dx, al
    jmp next_byte

done:
    hlt
    jmp done

message:
    .asciz "Hello from Mini VMM!\r\n"

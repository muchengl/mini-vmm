# A 16-bit guest that reads complete lines from the COM1 console.
.intel_syntax noprefix
.code16
.text
.global _start
.equ COM1, 0x3f8
.equ LINE_STATUS, COM1 + 5
.equ MAX_LINE, 80

_start:
    cli
    cld
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x8000         # CALL and RET use the guest stack.
    xor bx, bx             # BL remembers a CR so we can skip the LF in CRLF.
    mov si, offset welcome
    call print

prompt:
    mov si, offset marker
    call print
    mov di, offset line

read_byte:
    mov dx, LINE_STATUS
    in al, dx
    test al, 1             # Bit 0 means the receiver has a byte.
    jz read_byte
    mov dx, COM1
    in al, dx              # Consume the byte advertised by the status register.

    cmp al, 4              # Ctrl-D or end of host input
    je done
    cmp al, 13
    je carriage_return
    cmp al, 10
    je line_feed
    xor bl, bl
    cmp al, 32             # Keep printable ASCII only.
    jb read_byte
    cmp al, 126
    ja read_byte
    cmp di, offset line + MAX_LINE
    jae read_byte          # Discard excess bytes until the next line.
    stosb
    jmp read_byte

carriage_return:
    mov bl, 1
    jmp submit
line_feed:
    test bl, bl
    mov bl, 0
    jnz read_byte

submit:
    mov byte ptr [di], 0
    mov di, offset line
    mov si, offset quit
    mov cx, 5              # Compare "exit" including its terminating zero.
    repe cmpsb
    je done

    mov si, offset reply
    call print
    mov si, offset line
    call print
    mov si, offset newline
    call print
    jmp prompt

done:
    hlt
    jmp done

# Write the zero-terminated string at DS:SI to COM1.
print:
    mov dx, COM1
next_char:
    lodsb
    test al, al
    jz printed
    out dx, al
    jmp next_char
printed:
    ret

welcome: .asciz "Welcome to Mini VMM!\r\n"
marker:  .asciz "> "
reply:   .asciz "You typed: "
newline: .asciz "\r\n"
quit:    .asciz "exit"
line:    .space MAX_LINE + 1

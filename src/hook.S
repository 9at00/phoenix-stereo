.intel_syntax noprefix
.text
        cmp     dword ptr [rcx+0x74], 2
        jne     out
        cmp     dword ptr [rcx+0x94], 48000
        jne     out
        cmp     edx, 4002
        je      bitrate
        cmp     edx, 4010
        je      complexity
        cmp     edx, 4006
        je      zero
        cmp     edx, 4012
        je      zero
        cmp     edx, 4014
        je      zero
        cmp     edx, 4016
        jne     out
zero:   xor     r8d, r8d
        jmp     out
complexity:
        mov     r8d, 10
        jmp     out
bitrate:
        mov     dword ptr [rcx+0x98], 0
        mov     dword ptr [rcx+0x40], 1
        mov     dword ptr [rcx+0x7c], 2
        mov     dword ptr [rcx+0x80], 3002
        mov     dword ptr [rcx+0x84], 1105
        mov     dword ptr [rcx+0x88], 1105
        mov     dword ptr [rcx+0x14], 16000
        mov     dword ptr [rcx+0x8c], 1002
        mov     dword ptr [rcx+0x3798], 1002
        mov     r8d, 0x11223344
out:    mov     [rsp+0x10], edx
        mov     [rsp+0x18], r8
        .byte   0xe9
        .long   0

OPTION CASEMAP:NONE

EXTERN AsmHookSetCameraPosition : PROC
EXTERN AsmHookSetCameraInterest : PROC
EXTERN AsmHookSetCameraRotation : PROC
EXTERN AsmHookSetCameraFOV      : PROC

.CODE

; uint64_t VerifyPosThunkPreservesCanaries(const float vec[3])
; Populates volatile registers with known canary patterns and verifies they survive AsmHookSetCameraPosition.
VerifyPosThunkPreservesCanaries PROC
    sub     rsp, 48h
    mov     rax, 0CAFEBABE11223344h
    mov     rdx, 0DEADBEEF55667788h
    mov     r8,  0123456789ABCDEF0h
    mov     r9,  0FEDCBA9876543210h
    mov     r10, 0AAAABBBBCCCCDDDDh
    mov     r11, 01111222233334444h

    call    AsmHookSetCameraPosition

    mov     rcx, 0CAFEBABE11223344h
    cmp     rax, rcx
    jne     fail
    mov     rcx, 0DEADBEEF55667788h
    cmp     rdx, rcx
    jne     fail
    mov     rcx, 0123456789ABCDEF0h
    cmp     r8, rcx
    jne     fail
    mov     rcx, 0FEDCBA9876543210h
    cmp     r9, rcx
    jne     fail
    mov     rcx, 0AAAABBBBCCCCDDDDh
    cmp     r10, rcx
    jne     fail
    mov     rcx, 01111222233334444h
    cmp     r11, rcx
    jne     fail

    mov     eax, 1
    add     rsp, 48h
    ret
fail:
    xor     eax, eax
    add     rsp, 48h
    ret
VerifyPosThunkPreservesCanaries ENDP

END

OPTION CASEMAP:NONE

EXTERN CppHookSetCameraInterest : PROC
EXTERN CppHookSetCameraPosition : PROC
EXTERN CppHookSetCameraRotation : PROC
EXTERN CppHookSetCameraFOV      : PROC

.CODE

LTCG_THUNK MACRO ThunkName, TargetProc
ThunkName PROC FRAME
    sub     rsp, 0C8h
    .allocstack 0C8h
    .endprolog

    mov     qword ptr [rsp+80h], rax
    mov     qword ptr [rsp+88h], rcx
    mov     qword ptr [rsp+90h], rdx
    mov     qword ptr [rsp+98h], r8
    mov     qword ptr [rsp+0A0h], r9
    mov     qword ptr [rsp+0A8h], r10
    mov     qword ptr [rsp+0B0h], r11
    pushfq
    pop     rax
    mov     qword ptr [rsp+0B8h], rax

    movups  xmmword ptr [rsp+20h], xmm0
    movups  xmmword ptr [rsp+30h], xmm1
    movups  xmmword ptr [rsp+40h], xmm2
    movups  xmmword ptr [rsp+50h], xmm3
    movups  xmmword ptr [rsp+60h], xmm4
    movups  xmmword ptr [rsp+70h], xmm5

    ; Restore rax only in case not needed, rcx & xmm0 remain incoming args
    mov     rax, qword ptr [rsp+80h]
    call    TargetProc

    movups  xmm5, xmmword ptr [rsp+70h]
    movups  xmm4, xmmword ptr [rsp+60h]
    movups  xmm3, xmmword ptr [rsp+50h]
    movups  xmm2, xmmword ptr [rsp+40h]
    movups  xmm1, xmmword ptr [rsp+30h]
    movups  xmm0, xmmword ptr [rsp+20h]

    push    qword ptr [rsp+0B8h]
    popfq
    mov     r11, qword ptr [rsp+0B0h]
    mov     r10, qword ptr [rsp+0A8h]
    mov     r9,  qword ptr [rsp+0A0h]
    mov     r8,  qword ptr [rsp+98h]
    mov     rdx, qword ptr [rsp+90h]
    mov     rcx, qword ptr [rsp+88h]
    mov     rax, qword ptr [rsp+80h]

    lea     rsp, [rsp+0C8h]
    ret
ThunkName ENDP
ENDM

LTCG_THUNK AsmHookSetCameraInterest, CppHookSetCameraInterest
LTCG_THUNK AsmHookSetCameraPosition, CppHookSetCameraPosition
LTCG_THUNK AsmHookSetCameraRotation, CppHookSetCameraRotation
LTCG_THUNK AsmHookSetCameraFOV,      CppHookSetCameraFOV

END

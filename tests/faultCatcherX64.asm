; Register probe of the fault catcher tests, Windows x64 (ml64).
;
; xstlPlantAndLoad plants rax, rdx, rcx, r8, r9, r10 and r11 from the block that
; rcx points to: block[n] is the value of register n (DWARF numbering), and the
; block is the base register r11 itself. rdx holds the protected page, and the
; load through it faults. Before the load it stores the address of that load in
; block[35], so the test can check the fault's program counter exactly. The fault catcher sets the program counter to
; xstlPlantResume, which stores 77 in the result slot (block index 34) and
; returns. Only volatile registers are written, so the C caller is not affected.
;
; xstlResumeAddress returns the address of xstlPlantResume.

PUBLIC xstlPlantAndLoad
PUBLIC xstlResumeAddress

.code

xstlPlantAndLoad PROC
    mov r11, rcx
    lea rax, xstlPlantFault
    mov QWORD PTR [r11+280], rax
    mov rax, QWORD PTR [r11]
    mov rcx, QWORD PTR [r11+16]
    mov r8, QWORD PTR [r11+64]
    mov r9, QWORD PTR [r11+72]
    mov r10, QWORD PTR [r11+80]
    mov rdx, QWORD PTR [r11+8]
xstlPlantFault:
    mov rax, QWORD PTR [rdx]
xstlPlantAndLoad ENDP

; The fault catcher resumes here: it is not reached by falling through, because
; the load above always faults. A label inside xstlPlantAndLoad would be local to
; that PROC, so the resume is a PROC of its own.
xstlPlantResume PROC
    mov QWORD PTR [r11+272], 77
    ret
xstlPlantResume ENDP

xstlResumeAddress PROC
    lea rax, xstlPlantResume
    ret
xstlResumeAddress ENDP

END

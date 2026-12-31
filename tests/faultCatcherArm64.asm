; Register probe of the fault catcher tests, Windows ARM64 (armasm64).
;
; xstlPlantAndLoad takes the block in x0 and plants x0 to x17 from it:
; block[n] is the value of register n. The base register is x16 and the
; protected page is x17, and the load through x17 faults. The fault catcher sets
; the program counter to xstlPlantResume, which stores 77 in the result slot
; (block index 34) and returns. Before the load it stores the address of that
; load in block index 35, so the test can check the fault's program counter exactly. Only volatile registers are written (x0 to x17),
; so the C caller is not affected.
;
; xstlResumeAddress returns the address of xstlPlantResume.

        AREA |.text|, CODE, READONLY

        EXPORT xstlPlantAndLoad
        EXPORT xstlResumeAddress

xstlPlantAndLoad
        mov     x16, x0
        adr     x1, xstlPlantFault
        str     x1, [x16, #280]
        ldr     x0, [x16, #0]
        ldr     x1, [x16, #8]
        ldr     x2, [x16, #16]
        ldr     x3, [x16, #24]
        ldr     x4, [x16, #32]
        ldr     x5, [x16, #40]
        ldr     x6, [x16, #48]
        ldr     x7, [x16, #56]
        ldr     x8, [x16, #64]
        ldr     x9, [x16, #72]
        ldr     x10, [x16, #80]
        ldr     x11, [x16, #88]
        ldr     x12, [x16, #96]
        ldr     x13, [x16, #104]
        ldr     x14, [x16, #112]
        ldr     x15, [x16, #120]
        ldr     x17, [x16, #136]
xstlPlantFault
        ldr     x2, [x17]
xstlPlantResume
        mov     x0, #77
        str     x0, [x16, #272]
        ret

xstlResumeAddress
        adr     x0, xstlPlantResume
        ret

        END

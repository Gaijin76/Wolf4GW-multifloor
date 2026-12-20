.386
.MODEL  flat

AREATILE equ 107
NUMAREAS equ 37

.code

;============================================================================
; void __cdecl AsmDrawWallFast(byte *vmem, int count, long z_fp, long z_step,
;                              const byte *tex, const byte *slut, int is_tall)
;============================================================================
public _AsmDrawWallFast
_AsmDrawWallFast proc near
        push    ebx
        push    esi
        push    edi
        push    ebp

        mov     ecx, [esp + 24]         ; count
        test    ecx, ecx
        jle     @@dw_done

        mov     edi, [esp + 20]         ; vmem
        mov     edx, [esp + 28]         ; z_fp
        mov     ebp, [esp + 32]         ; z_step
        mov     esi, [esp + 36]         ; tex
        mov     ebx, [esp + 40]         ; slut (always non-NULL)
        mov     eax, [esp + 44]         ; is_tall
        test    eax, eax
        jnz     @@dw_tall

        not     edx                     ; ~(z_fp) = -1 - z_fp
        neg     ebp                     ; -z_step -> add edx, ebp == ~(z_fp + z_step)
@@dw_norm:
        mov     eax, edx
        add     edx, ebp
        sar     eax, 16
        and     eax, 63
        dec     ecx
        mov     al, [esi + eax]
        mov     al, [ebx + eax]
        mov     [edi], al
        lea     edi, [edi - 80]
        jnz     @@dw_norm
        jmp     @@dw_done

@@dw_tall:
        mov     eax, edx
        add     edx, ebp
        sar     eax, 16
        cmp     eax, 63
        je      @@dw_r1
        cmp     eax, 64
        je      @@dw_r62
        not     eax
        and     eax, 63
        jmp     @@dw_tdraw
@@dw_r1:
        mov     eax, 1
        jmp     @@dw_tdraw
@@dw_r62:
        mov     eax, 62
@@dw_tdraw:
        mov     al, [esi + eax]
        mov     al, [ebx + eax]
        mov     [edi], al
        sub     edi, 80
        dec     ecx
        jnz     @@dw_tall

@@dw_done:
        pop     ebp
        pop     edi
        pop     esi
        pop     ebx
        ret
_AsmDrawWallFast endp

;============================================================================
; void __cdecl AsmDrawVaultSpan(byte *vmem, int count, long z_fp, long z_step,
;                               long v_fp, long v_step, const byte *tex_base,
;                               const byte *slut, int mode)
; mode: 0 = clamp row [3..60], normal v
;       1 = tall wall row (ztop=128), normal v
;       2 = tall wall row (ztop=128), flipped v
;============================================================================
public _AsmDrawVaultSpan
_AsmDrawVaultSpan proc near
        push    ebx
        push    esi
        push    edi
        push    ebp

        mov     ecx, [esp + 24]         ; count
        test    ecx, ecx
        jle     @@vs_done

        mov     edi, [esp + 20]         ; vmem
        mov     edx, [esp + 28]         ; z_fp
        mov     ebx, [esp + 36]         ; v_fp
        mov     ebp, [esp + 48]         ; slut (always non-NULL)
        mov     eax, [esp + 52]         ; mode
        test    eax, eax
        jz      @@vs_clamp
        cmp     eax, 1
        je      @@as_norm
        jmp     @@as_flip

@@vs_clamp:
        mov     eax, ebx
        sar     eax, 16
        and     eax, 63
        shl     eax, 6
        mov     esi, edx
        sar     esi, 16
        not     esi
        and     esi, 63
        cmp     esi, 3
        jge     @@vs_c60
        mov     esi, 3
        jmp     @@vs_px
@@vs_c60:
        cmp     esi, 60
        jle     @@vs_px
        mov     esi, 60
@@vs_px:
        add     eax, esi
        add     eax, [esp + 44]         ; tex_base
        movzx   eax, byte ptr [eax]
        mov     al, [ebp + eax]
        mov     [edi], al
        add     edi, 80
        add     edx, [esp + 32]         ; z_step
        add     ebx, [esp + 40]         ; v_step
        dec     ecx
        jnz     @@vs_clamp
        jmp     @@vs_done

@@as_norm:
        mov     eax, ebx
        sar     eax, 16
        and     eax, 63
        shl     eax, 6
        mov     esi, edx
        sar     esi, 16
        not     esi
        and     esi, 63
        jz      @@asn_r1
        cmp     esi, 63
        je      @@asn_r62
        jmp     @@asn_px
@@asn_r1:
        mov     esi, 1
        jmp     @@asn_px
@@asn_r62:
        mov     esi, 62
@@asn_px:
        add     eax, esi
        add     eax, [esp + 44]         ; tex_base
        movzx   eax, byte ptr [eax]
        mov     al, [ebp + eax]
        mov     [edi], al
        add     edi, 80
        add     edx, [esp + 32]         ; z_step
        add     ebx, [esp + 40]         ; v_step
        dec     ecx
        jnz     @@as_norm
        jmp     @@vs_done

@@as_flip:
        mov     eax, ebx
        sar     eax, 16
        and     eax, 63
        xor     eax, 63
        shl     eax, 6
        mov     esi, edx
        sar     esi, 16
        not     esi
        and     esi, 63
        jz      @@asf_r1
        cmp     esi, 63
        je      @@asf_r62
        jmp     @@asf_px
@@asf_r1:
        mov     esi, 1
        jmp     @@asf_px
@@asf_r62:
        mov     esi, 62
@@asf_px:
        add     eax, esi
        add     eax, [esp + 44]         ; tex_base
        movzx   eax, byte ptr [eax]
        mov     al, [ebp + eax]
        mov     [edi], al
        add     edi, 80
        add     edx, [esp + 32]         ; z_step
        add     ebx, [esp + 40]         ; v_step
        dec     ecx
        jnz     @@as_flip

@@vs_done:
        pop     ebp
        pop     edi
        pop     esi
        pop     ebx
        ret
_AsmDrawVaultSpan endp

;============================================================================
; void __cdecl AsmDrawPlaneRow(byte *dst, int row_bytes, long wx, long wy,
;                              long step4_x, long step4_y, const word *map0,
;                              byte *const *area_ftex, const byte *area_dark,
;                              const byte *lit_slut, const byte *dark_slut,
;                              const byte *cur_ftex, const byte *cur_slut)
;============================================================================
public _AsmDrawPlaneRow
_AsmDrawPlaneRow proc near
        push    ebx
        push    esi
        push    edi
        push    ebp
        sub     esp, 12

        mov     ecx, [esp + 36]         ; row_bytes
        test    ecx, ecx
        jle     @@pr_done

        mov     edi, [esp + 32]         ; dst
        lea     eax, [edi + ecx]
        mov     [esp + 8], eax          ; end_dst
        mov     dword ptr [esp + 0], -1 ; prev_tx
        mov     dword ptr [esp + 4], -1 ; prev_ty
        mov     edx, [esp + 40]         ; wx
        mov     ebx, [esp + 44]         ; wy
        mov     esi, [esp + 76]         ; cur_ftex
        mov     ebp, [esp + 80]         ; cur_slut

@@pr_loop:
        mov     eax, edx
        sar     eax, 16                 ; tx
        mov     ecx, ebx
        sar     ecx, 16                 ; ty
        cmp     eax, [esp + 0]
        jne     @@pr_newtile
        cmp     ecx, [esp + 4]
        jne     @@pr_newtile
@@pr_draw:
        mov     eax, edx
        shr     eax, 4
        mov     ecx, ebx
        shr     ecx, 10
        and     eax, 0fc0h
        and     ecx, 63
        or      eax, ecx
        movzx   eax, byte ptr [esi + eax]
        mov     al, [ebp + eax]
        mov     [edi], al
        inc     edi
        add     edx, [esp + 48]         ; step4_x
        add     ebx, [esp + 52]         ; step4_y
        cmp     edi, [esp + 8]          ; end_dst
        jb      @@pr_loop
        jmp     @@pr_done

@@pr_newtile:
        mov     [esp + 0], eax          ; prev_tx = tx
        mov     [esp + 4], ecx          ; prev_ty = ty
        cmp     eax, 64
        jae     @@pr_draw
        cmp     ecx, 64
        jae     @@pr_draw
        shl     ecx, 6
        add     ecx, eax
        mov     eax, [esp + 56]         ; map0
        movzx   eax, word ptr [eax + ecx * 2]
        sub     eax, AREATILE
        cmp     eax, NUMAREAS
        jae     @@pr_draw
        mov     ecx, [esp + 60]         ; area_ftex
        mov     esi, [ecx + eax * 4]
        mov     ecx, [esp + 64]         ; area_dark
        cmp     byte ptr [ecx + eax], 0
        mov     ebp, [esp + 68]         ; lit_slut
        je      @@pr_draw
        mov     ebp, [esp + 72]         ; dark_slut
        jmp     @@pr_draw

@@pr_done:
        add     esp, 12
        pop     ebp
        pop     edi
        pop     esi
        pop     ebx
        ret
_AsmDrawPlaneRow endp

;============================================================================
; void __cdecl AsmDrawPlaneRowMip16(...) - 16x16 mipmap (256 B per texture)
;============================================================================
public _AsmDrawPlaneRowMip16
_AsmDrawPlaneRowMip16 proc near
        push    ebx
        push    esi
        push    edi
        push    ebp
        sub     esp, 12

        mov     ecx, [esp + 36]
        test    ecx, ecx
        jle     @@m16_done

        mov     edi, [esp + 32]
        lea     eax, [edi + ecx]
        mov     [esp + 8], eax
        mov     dword ptr [esp + 0], -1
        mov     dword ptr [esp + 4], -1
        mov     edx, [esp + 40]
        mov     ebx, [esp + 44]
        mov     esi, [esp + 76]
        mov     ebp, [esp + 80]

@@m16_loop:
        mov     eax, edx
        sar     eax, 16
        mov     ecx, ebx
        sar     ecx, 16
        cmp     eax, [esp + 0]
        jne     @@m16_newtile
        cmp     ecx, [esp + 4]
        jne     @@m16_newtile
@@m16_draw:
        mov     eax, edx
        shr     eax, 8
        mov     ecx, ebx
        shr     ecx, 12
        and     eax, 0f0h
        and     ecx, 15
        or      eax, ecx
        movzx   eax, byte ptr [esi + eax]
        mov     al, [ebp + eax]
        mov     [edi], al
        inc     edi
        add     edx, [esp + 48]
        add     ebx, [esp + 52]
        cmp     edi, [esp + 8]
        jb      @@m16_loop
        jmp     @@m16_done

@@m16_newtile:
        mov     [esp + 0], eax
        mov     [esp + 4], ecx
        cmp     eax, 64
        jae     @@m16_draw
        cmp     ecx, 64
        jae     @@m16_draw
        shl     ecx, 6
        add     ecx, eax
        mov     eax, [esp + 56]
        movzx   eax, word ptr [eax + ecx * 2]
        sub     eax, AREATILE
        cmp     eax, NUMAREAS
        jae     @@m16_draw
        mov     ecx, [esp + 60]
        mov     esi, [ecx + eax * 4]
        mov     ecx, [esp + 64]
        cmp     byte ptr [ecx + eax], 0
        mov     ebp, [esp + 68]
        je      @@m16_draw
        mov     ebp, [esp + 72]
        jmp     @@m16_draw

@@m16_done:
        add     esp, 12
        pop     ebp
        pop     edi
        pop     esi
        pop     ebx
        ret
_AsmDrawPlaneRowMip16 endp

;============================================================================
; void __cdecl AsmDrawPlaneRowMip8(...) - 8x8 mipmap (64 B per texture)
;============================================================================
public _AsmDrawPlaneRowMip8
_AsmDrawPlaneRowMip8 proc near
        push    ebx
        push    esi
        push    edi
        push    ebp
        sub     esp, 12

        mov     ecx, [esp + 36]
        test    ecx, ecx
        jle     @@m8_done

        mov     edi, [esp + 32]
        lea     eax, [edi + ecx]
        mov     [esp + 8], eax
        mov     dword ptr [esp + 0], -1
        mov     dword ptr [esp + 4], -1
        mov     edx, [esp + 40]
        mov     ebx, [esp + 44]
        mov     esi, [esp + 76]
        mov     ebp, [esp + 80]

@@m8_loop:
        mov     eax, edx
        sar     eax, 16
        mov     ecx, ebx
        sar     ecx, 16
        cmp     eax, [esp + 0]
        jne     @@m8_newtile
        cmp     ecx, [esp + 4]
        jne     @@m8_newtile
@@m8_draw:
        mov     eax, edx
        shr     eax, 10
        mov     ecx, ebx
        shr     ecx, 13
        and     eax, 38h
        and     ecx, 7
        or      eax, ecx
        movzx   eax, byte ptr [esi + eax]
        mov     al, [ebp + eax]
        mov     [edi], al
        inc     edi
        add     edx, [esp + 48]
        add     ebx, [esp + 52]
        cmp     edi, [esp + 8]
        jb      @@m8_loop
        jmp     @@m8_done

@@m8_newtile:
        mov     [esp + 0], eax
        mov     [esp + 4], ecx
        cmp     eax, 64
        jae     @@m8_draw
        cmp     ecx, 64
        jae     @@m8_draw
        shl     ecx, 6
        add     ecx, eax
        mov     eax, [esp + 56]
        movzx   eax, word ptr [eax + ecx * 2]
        sub     eax, AREATILE
        cmp     eax, NUMAREAS
        jae     @@m8_draw
        mov     ecx, [esp + 60]
        mov     esi, [ecx + eax * 4]
        mov     ecx, [esp + 64]
        cmp     byte ptr [ecx + eax], 0
        mov     ebp, [esp + 68]
        je      @@m8_draw
        mov     ebp, [esp + 72]
        jmp     @@m8_draw

@@m8_done:
        add     esp, 12
        pop     ebp
        pop     edi
        pop     esi
        pop     ebx
        ret
_AsmDrawPlaneRowMip8 endp

end

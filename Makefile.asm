.EXTENSIONS:
.EXTENSIONS: .EXE .OBJ .ASM .CPP

ASM = wasm
CXX = wpp386
LD  = wlink

ASMFLAGS = -mf -5r -w4 -e25 -zq
CXXFLAGS = -w4 -e25 -j -zp1 -zq -ot -oi -ol -or -s -5r -bt=dos -mf
SAFE_CXXFLAGS = -w4 -e25 -j -zp1 -zq -od -5r -bt=dos -mf
DRAW_CXXFLAGS = -w4 -e25 -j -zp1 -zq -ot -oi -ol -or -oe -s -fp5 -5r -bt=dos -mf

OBJS = ID_US_A.OBJ WL_DRAW_A.OBJ GAMEPAL.OBJ ID_CA.OBJ ID_IN.OBJ ID_PM.OBJ &
       ID_SD.OBJ ID_US_1.OBJ ID_VH.OBJ ID_VL.OBJ SIGNON.OBJ WL_ACT1.OBJ &
       WL_ACT2.OBJ WL_AGENT.OBJ WL_DEBUG.OBJ WL_DRAW_ASM.OBJ WL_GAME.OBJ &
       WL_INTER.OBJ WL_MAIN.OBJ WL_MENU.OBJ WL_PLAY.OBJ WL_STATE.OBJ WL_TEXT.OBJ

WOLF3DA.EXE: $(OBJS)
	@%create link_asm.rsp
	@for %i in ($(OBJS)) do @%append link_asm.rsp file %i
	$(LD) name WOLF3DA.EXE SYS dos4g op m op maxe=25 @link_asm.rsp
	@rm -f link_asm.rsp

WL_DRAW_ASM.OBJ: WL_DRAW.CPP
	$(CXX) WL_DRAW.CPP $(DRAW_CXXFLAGS) -DUSE_ASM -fo=WL_DRAW_ASM.OBJ

ID_IN.OBJ: ID_IN.CPP
	$(CXX) ID_IN.CPP $(SAFE_CXXFLAGS) -fo=ID_IN.OBJ

ID_SD.OBJ: ID_SD.CPP
	$(CXX) ID_SD.CPP $(SAFE_CXXFLAGS) -fo=ID_SD.OBJ

.ASM.OBJ:
	$(ASM) $[@ $(ASMFLAGS) -fo=$@

.CPP.OBJ:
	$(CXX) $[@ $(CXXFLAGS) -fo=$@

clean: .SYMBOLIC
	rm -f WL_DRAW_ASM.OBJ WL_DRAW_A.OBJ WOLF3DA.EXE link_asm.rsp

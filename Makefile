.EXTENSIONS:
.EXTENSIONS: .EXE .OBJ .ASM .CPP

ASM = wasm
CXX = wpp386
LD  = wlink

ASMFLAGS = -mf -5r -w4 -e25 -zq
CXXFLAGS = -w4 -e25 -j -zp1 -zq -ot -oi -ol -or -s -5r -bt=dos -mf
SAFE_CXXFLAGS = -w4 -e25 -j -zp1 -zq -od -5r -bt=dos -mf
DRAW_CXXFLAGS = -w4 -e25 -j -zp1 -zq -ot -oi -ol -or -oe -s -fp5 -5r -bt=dos -mf

OBJS = ID_US_A.OBJ GAMEPAL.OBJ ID_CA.OBJ ID_IN.OBJ ID_PM.OBJ ID_SD.OBJ &
       ID_US_1.OBJ ID_VH.OBJ ID_VL.OBJ SIGNON.OBJ WL_ACT1.OBJ WL_ACT2.OBJ &
       WL_AGENT.OBJ WL_DEBUG.OBJ WL_DRAW.OBJ WL_GAME.OBJ WL_INTER.OBJ &
       WL_MAIN.OBJ WL_MENU.OBJ WL_PLAY.OBJ WL_STATE.OBJ WL_TEXT.OBJ

WOLF3D.EXE: $(OBJS)
	@%create link.rsp
	@for %i in ($(OBJS)) do @%append link.rsp file %i
	$(LD) name WOLF3D.EXE SYS dos4g op m op maxe=25 @link.rsp
	@rm -f link.rsp

WL_DRAW.OBJ: WL_DRAW.CPP
	$(CXX) WL_DRAW.CPP $(DRAW_CXXFLAGS) -fo=WL_DRAW.OBJ

ID_IN.OBJ: ID_IN.CPP
	$(CXX) ID_IN.CPP $(SAFE_CXXFLAGS) -fo=ID_IN.OBJ

ID_SD.OBJ: ID_SD.CPP
	$(CXX) ID_SD.CPP $(SAFE_CXXFLAGS) -fo=ID_SD.OBJ

.ASM.OBJ:
	$(ASM) $[@ $(ASMFLAGS) -fo=$@

.CPP.OBJ:
	$(CXX) $[@ $(CXXFLAGS) -fo=$@

clean: .SYMBOLIC
	rm -f *.OBJ *.obj *.rsp WOLF3D.EXE WOLF3D.MAP WOLF3D.SYM

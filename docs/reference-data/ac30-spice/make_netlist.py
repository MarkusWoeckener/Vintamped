import sys
amp=float(sys.argv[1]); raw,scr,pi=[float(x) for x in open(sys.argv[2]).readline().split()[2::2]]
a=11.180339887498949
el84="""
.param mu=20.620027527817157 G=0.002704188650159398 ex=1.5601762699807593 S=1.7330996870982192 r0=0.09136926016621562 kvb=10.114796425400812 vl=1538.5055539546574 c=1.3422825242567398 kd=1.009026439195584
.func spl(x,s) {s*(ln(1+exp(min(x/s,30)))+max(x/s-30,0))}
.func ik(vg,vs) {G*exp(ex*ln(max(spl(vg+vs/mu+c,S),1e-30)))}
.func kn(va) {(2/3.141592653589793)*atan(spl(va,0.25)/kvb)}
.func iA(vg,vs,va) {ik(vg,vs)*(1-r0)*kn(va)*(1+spl(va,0.25)/vl)}
.func iS(vg,vs,va) {ik(vg,vs)*(r0+kd*(1-r0)*(1-kn(va)))}
"""
net=f"""* AC30 PI + output stage, same device laws as the C++ model
{el84}
Vin src 0 sin(0 {amp} 110)
R9 src MIX 220k
R7 MIX 0 220k
C5 MIX G1 47n
R8 G1 TL 1Meg
C7 G2 0 47n
R17 G2 TL 1Meg
R16 K TL 1.2k
R15 TL 0 47k
Vpi PIR 0 {pi}
R18 PIR P1 100k
R19 PIR P2 100k
a1 %vd(G1 K) %vd(P1 K) %id(P1 K) ge
a2 %vd(G2 K) %vd(P2 K) %id(P2 K) ge
.model ge table2d (offset=0.0 gain=1 order=2 file="data_sheet_12ax7.tbl")
BG1 G1 K I={{max(V(G1,K),0)**2/1000}}
BG2 G2 K I={{max(V(G2,K),0)**2/1000}}
C6 P1 U1 0.15u
C9 P2 U2 0.15u
R21 U1 0 220k
R20 U2 0 220k
RVR3 U1 X 250001
C10 X U2 4.7n
RS1 U1 GP1 750
RS2 U2 GP2 750
BIG1 GP1 KE I={{2e-3*max(V(GP1,KE),0)**2}}
BIG2 GP2 KE I={{2e-3*max(V(GP2,KE),0)**2}}
Vscr SCR 0 {scr}
RSc1 SCR S1 50
RSc2 SCR S2 50
BA1 A1 0 V={{{raw}-{a}*V(VS)}}
BA2 A2 0 V={{{raw}+{a}*V(VS)}}
BIa1 A1 KE I={{2*iA(V(GP1,KE),V(S1,KE),V(A1,KE))}}
BIa2 A2 KE I={{2*iA(V(GP2,KE),V(S2,KE),V(A2,KE))}}
BIs1 S1 KE I={{2*iS(V(GP1,KE),V(S1,KE),V(A1,KE))}}
BIs2 S2 KE I={{2*iS(V(GP2,KE),V(S2,KE),V(A2,KE))}}
BSEC 0 VS I={{{a}*(2*iA(V(GP1,KE),V(S1,KE),V(A1,KE))-2*iA(V(GP2,KE),V(S2,KE),V(A2,KE)))}}
RL VS 0 8
CSH VS 0 100n
RCORE VS 0 100
RK KE 0 50
CK KE 0 250u
.options reltol=1e-5 abstol=1e-12 vntol=1e-7 method=trap
.control
pre_codemodel table.cm
op
print v(KE) v(K) v(P1) v(TL) v(U1)
tran 5.2083333333u 1 0 1u
linearize v(VS) v(KE) v(U1) v(U2) v(K)
wrdata sp{sys.argv[3]}.txt v(VS) v(KE) v(U1) v(U2) v(K)
quit
.endc
.end
"""
open(f"ac30_{sys.argv[3]}.cir","w").write(net)

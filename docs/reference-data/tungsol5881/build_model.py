import json,numpy as np
from pathlib import Path
from scipy.interpolate import PchipInterpolator
r=Path(__file__).resolve().parent; pts=json.load(open(r/'digitized.json'))['points']
curves={}
for g in sorted(set(q['Vg'] for q in pts if q['family']=='fixed250' and q['kind']=='Ia' and q['split']=='train')):
 a=[q for q in pts if q['family']=='fixed250' and q['kind']=='Ia' and q['split']=='train' and q['Vg']==g]
 x=np.array([0]+[q['Vp'] for q in a]);y=np.array([0]+[q['mA'] for q in a]);u,inv=np.unique(x,return_inverse=True);y=np.array([y[inv==i].mean() for i in range(len(u))]);curves[g]=(u,y,PchipInterpolator(u,y))
def curve(g,p):
 x,y,fn=curves[g]
 return float(max(0,fn(p) if p<=x[-1] else y[-1]+(p-x[-1])*(y[-1]-y[-2])/(x[-1]-x[-2])))

from scipy.optimize import least_squares
# 250V source family, directly interpolated in current (preserves visible valleys).
def family(g,p):
 x=list(curves);y=[curve(gg,p) for gg in x];return float(max(0,PchipInterpolator(x,y)(g)))
# Measured UL far-grid tail only, normalized by the measured -25V curve.
tail=[q for q in pts if q['family']=='ul' and q['split']=='train' and q['Vp']>=150 and q['Vg']/(q['Vs']/250)<-25]
xx=np.array([q['Vg']/(q['Vs']/250) for q in tail]);yy=np.array([q['mA']/(q['Vs']/250)**1.5/max(curve(-25,q['Vp']/(q['Vs']/250)),1e-6) for q in tail])
def tail_f(q,g):
 c,e=q;return np.maximum((g-c)/(-25-c),0)**e
fit=least_squares(lambda q:(tail_f(q,xx)-yy)/np.maximum(yy,.05),[-50,3],bounds=([-100,1],[-35,10]))
print('tail params',fit.x)
# Local zero-grid screen family defines screen-voltage correction.
screens={}
for s in [50,100,150,250,300]:
 a=[q for q in pts if q['family']=='zero_grid' and q['Vs']==s and q['split']=='train'];x=np.array([0]+[q['Vp'] for q in a]);y=np.array([0]+[q['mA'] for q in a]);screens[s]=(x,y,PchipInterpolator(x,y))
def zero(s,p):
 scale=1
 if s>300:scale=(s/300)**1.5;p*=300/s;s=300
 if s<50:scale=(s/50)**1.5;p*=50/max(s,1e-9);s=50
 yy=[]
 for ss,(x,y,fn) in screens.items():yy.append(curve(0,p) if ss==250 else max(0,float(fn(p) if p<=x[-1] else y[-1]+(p-x[-1])*(y[-1]-y[-2])/(x[-1]-x[-2]))))
 base=float(PchipInterpolator(list(screens),yy)(s));axis=list(screens)
 k=min(max(np.searchsorted(axis,s,side='right')-1,0),len(axis)-2);s0,s1=axis[k:k+2];lo,hi=yy[k:k+2]
 if lo>0 and hi>lo:
  u=(s-s0)/(s1-s0);effective=s0+(s1-s0)*u*u*(3-2*u)
  raw=lo*(effective/s0)**1.5;end=lo*(s1/s0)**1.5
  cap=lambda x:.5*(x+hi-np.sqrt((x-hi)**2+1))
  a,b=cap(lo),cap(end)
  if b-a>1e-12:
   collection=lo+(hi-lo)*(cap(raw)-a)/(b-a);base+=16*u*u*(1-u)*(1-u)*(collection-base)
 return max(0,base)*scale

def plate(g,p,s):
 if p<=0 or s<=0:return 0.
 rr=s/250;gn=g/rr;pn=p/rr
 v=family(gn,pn) if gn>=-25 else curve(-25,pn)*float(tail_f(fit.x,gn))
 # Relative correction to normalized zero-grid family, explicit high-screen continuation.
 zbase=curve(0,pn)*rr**1.5
 return v*rr**1.5*(zero(s,p)/zbase if zbase>1e-10 else 1)
nom=json.load(open(r/'manufacturer-nominals.json'))

from scipy.interpolate import CubicHermiteSpline
# Screen trace: only training points enter this interpolant.
ispts=[q for q in pts if q['kind']=='Is' and q['split']=='train']
sp=np.array([q['Vp'] for q in ispts]);si=np.array([q['mA'] for q in ispts]);ispline=PchipInterpolator(sp,si)
def ibase(p):
 if p>sp[-1]:return si[-1]*np.exp(float(ispline.derivative()(sp[-1]))/si[-1]*(p-sp[-1]))
 return float(ispline(p))
factors=[]
for p,s,g,ia,Is,gm,rp in nom['single_tube']:
 rr=s/250;factors.append((g/rr,Is/rr**1.5/ibase(p/rr)))
for q in nom['pair_zero_signal']:
 rr=q['Vs']/250;factors.append((q['Vg']/rr,q['Is_mA']/2/rr**1.5/ibase(q['Va']/rr)))
factors.append((0,1));factors.sort();fg,fi=np.array(factors).T
sl=PchipInterpolator(fg,fi).derivative()(fg);sl[0]=fi[0]*fit.x[1]/(fg[0]-fit.x[0]);sl[-1]=0
fspline=CubicHermiteSpline(fg,fi,sl)
# Explicit nominal calibration, with local C2-supported corrections.
anchors=[]
for p,s,g,ia,Is,gm,rp in nom['single_tube']:
 b0=plate(g,p,s);bg=(plate(g+.001,p,s)-plate(g-.001,p,s))/.002;bp=(plate(g,p+.01,s)-plate(g,p-.01,s))/.02
 anchors.append((g,p,s,ia-b0,gm-bg,1000/rp-bp))
for q in nom['pair_zero_signal']:
 g,p,s=q['Vg'],q['Va'],q['Vs'];anchors.append((g,p,s,q['Ia_mA']/2-plate(g,p,s),0,0))
def fmt(x):return format(float(x),'.17g')
lines=[]
def emit(name,x,y,spline,linear='secant'):
 rows=[]
 for k in range(len(x)-1):rows.append([x[k],*spline.c[:,k]])
 slope=(y[-1]-y[-2])/(x[-1]-x[-2]) if linear=='secant' else float(spline.derivative()(x[-1]))
 rows.append([x[-1],0,0,slope,y[-1]])
 lines.append('inline constexpr std::array<Knot,'+str(len(rows))+'> '+name+'{{'+','.join('{'+','.join(map(fmt,row))+'}' for row in rows)+'}};')
for i,(g,(x,y,fn)) in enumerate(curves.items()):emit('p'+str(i),x,y,fn)
for i,(s,(x,y,fn)) in enumerate(screens.items()):
 if s!=250:emit('s'+str(i),x,y,fn)
emit('isTrace',sp,si,ispline,'derivative');emit('isFactor',fg,fi,fspline,'derivative')
lines.append('inline constexpr std::array<double,7> gridAxis{'+','.join(map(fmt,curves))+'};')
lines.append('inline constexpr std::array<double,5> screenAxis{50,100,150,250,300};')
lines.append('inline constexpr std::array<Curve,7> plateCurves{{'+','.join('{p'+str(i)+'.data(),p'+str(i)+'.size()}' for i in range(7))+'}};')
lines.append('inline constexpr std::array<Curve,5> screenCurves{{'+','.join('{'+n+'.data(),'+n+'.size()}' for n in ['s0','s1','s2','p3','s4'])+'}};')
lines.append('inline constexpr Curve screenTrace{isTrace.data(),isTrace.size()},screenFactor{isFactor.data(),isFactor.size()};')
lines.append('inline constexpr double cutoff='+fmt(fit.x[0])+',tailExponent='+fmt(fit.x[1])+',factorFirstGrid='+fmt(fg[0])+',factorFirstCurrent='+fmt(fi[0])+';')
lines.append('struct Anchor{double g,p,s,current,gm,gp;};')
lines.append('inline constexpr std::array<Anchor,5> anchors{{'+','.join('{'+','.join(map(fmt,a))+'}' for a in anchors)+'}};')
body=(r/'model_body.inc').read_text().replace('// COEFFICIENTS','\n'.join(lines))
header=Path(__file__).resolve().parents[3]/'src/dsp/wdf/TungSol5881.h'
header.write_text('#pragma once\n#include <array>\n#include <cmath>\n#include <cstddef>\n'+body,encoding='utf-8')
(r/'local-model-calibration.json').write_text(json.dumps(dict(tail=fit.x.tolist(),plate_anchors=anchors,screen_factors=factors,status='runtime candidate; independent fidelity gate separate'),indent=2))
print('generated',header)

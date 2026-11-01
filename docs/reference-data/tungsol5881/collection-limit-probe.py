exec(open('work/bassman-20261101/5881/screen-scaling-probe.py').read().split('for q in pts:')[0])
import math
# Child-Langmuir screen extraction within each measured interval, capped by
# the next measured collection curve. Endpoint easing makes C1 joins.
def proposed(s,p):
 axis=list(screens);k=min(max(np.searchsorted(axis,s,side='right')-1,0),len(axis)-2);s0,s1=axis[k:k+2]
 vals=[]
 for ss in [s0,s1]:
  x,y,fn=screens[ss];vals.append(curve(0,p) if ss==250 else max(0,float(fn(p) if p<=x[-1] else y[-1]+(p-x[-1])*(y[-1]-y[-2])/(x[-1]-x[-2]))))
 lo,hi=vals
 if hi<=lo:return lo+(hi-lo)*(s-s0)/(s1-s0)
 u=(s-s0)/(s1-s0);effective=s0+(s1-s0)*u*u*(3-2*u)
 raw=lo*(effective/s0)**1.5;end=lo*(s1/s0)**1.5
 # Smooth collection limit width1mA is below fixed2mA source uncertainty.
 eps=1.
 sm=lambda x:.5*(x+hi-math.sqrt((x-hi)**2+eps**2))
 a,b=sm(lo),sm(end)
 return lo+(hi-lo)*(sm(raw)-a)/(b-a)
for q in pts:
 if q['family']=='zero_grid' and q['split']=='holdout':
  pred=proposed(q['Vs'],q['Vp']);print(round(q['Vp'],3),round(q['mA'],3),round(pred,3),abs(pred-q['mA'])<=max(.1*q['mA'],2))

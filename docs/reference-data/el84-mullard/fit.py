import json, numpy as np
from scipy.optimize import least_squares
D=json.load(open('el84_data.json')); T=json.load(open('transfer_points.json'))
def model(p,Va,Vg2,Vg1):
    mu,G,ex,s,r0,kvb,Vl,kd=p
    E=Vg1+Vg2/mu
    Es=s*np.logaddexp(0,E/s)
    Ik=G*Es**ex
    kn=(2/np.pi)*np.arctan(Va/kvb)
    sl=(1+Va/Vl)
    Ia=Ik*(1-r0)*kn*sl
    Ig2=Ik*(r0+kd*(1-r0)*(1-kn))
    return Ia,Ig2
rows=[]
for t in D['table_454_1']: rows.append(('tab',t['Va'],t['Vg2'],t['Vg1'],t['Ia'],t['Ig2'],0.5))
for vg,pts in D['anode_454_3_Vg2_250_readings_mA'].items():
    for va,ia in pts: rows.append(('anode',va,250,float(vg),ia,None,2.5))
ia=sorted(T['ia']); 
for v,i in ia[::6]:
    if i>3: rows.append(('xfer',250,250,v,i,None,1.5))
for v,i in sorted(T['ig2'])[::3]:
    if v>-12: rows.append(('xferg2',250,250,v,None,i,0.6))
def res(p):
    r=[]
    for kind,va,vg2,vg1,ia,ig2,u in rows:
        a,g=model(p,va,vg2,vg1)
        if ia is not None: r.append((a*1e3-ia)/u)
        if ig2 is not None: r.append((g*1e3-ig2)/(u if kind!='tab' else 0.3))
    # push-pull quiescent with cathode bias self-consistency
    for q in D['table_454_2_pushpull_quiescent']:
        vk=10.0
        for _ in range(60):
            a,g=model(p,q['Va']-vk,q['Vg2']-vk,-vk)
            vk=0.5*vk+0.5*q['Rk_common']*2*(a+g)
        a,g=model(p,q['Va']-vk,q['Vg2']-vk,-vk)
        r.append((a*1e3-q['Ia'])/1.0); r.append((g*1e3-q['Ig2'])/0.4)
    a0,_=model(p,250,250,-7.3); a1,_=model(p,250,250,-7.29); a2,_=model(p,251,250,-7.3)
    r.append(((a1-a0)/0.01*1e3-11.3)/0.6); r.append((1/((a2-a0))/1e3-38)/4)
    return np.array(r)
p0=[19,0.0012,1.5,0.5,0.1,15,2000,0.5]
lb=[10,1e-5,1.1,0.05,0.02,1,200,0]; ub=[30,0.05,2.2,3,0.3,100,1e5,1]
f=least_squares(res,p0,bounds=(lb,ub))
p=f.x; print('params',dict(zip(['mu','G','ex','s','r0','kvb','Vl','kd'],[float(x) for x in p])))
print('cost',f.cost)
for kind,va,vg2,vg1,ia,ig2,u in rows:
    a,g=model(p,va,vg2,vg1)
    if kind in('tab',) or (kind=='anode' and va in (250,110,50,30,20)) : print(kind,va,vg2,vg1,'Ia',ia,round(a*1e3,1),'Ig2',ig2,round(g*1e3,2))
# gm, ra at table point
h=0.01
a0,_=model(p,250,250,-7.3); a1,_=model(p,250,250,-7.3+h); a2,_=model(p,250+1,250,-7.3)
print('gm mA/V',(a1-a0)/h*1e3,'ra k',1/((a2-a0)/1)/1e3)
for q in D['table_454_2_pushpull_quiescent']:
    vk=10.0
    for _ in range(80):
        a,g=model(p,q['Va']-vk,q['Vg2']-vk,-vk); vk=0.5*vk+0.5*q['Rk_common']*2*(a+g)
    print('pp',q,round(vk,2),round(a*1e3,2),round(g*1e3,2))
json.dump(dict(zip(['mu','G','ex','s','r0','kvb','Vl','kd'],[float(x) for x in p])),open('fit_params.json','w'),indent=1)

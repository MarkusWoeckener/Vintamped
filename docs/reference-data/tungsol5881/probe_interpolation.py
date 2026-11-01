import json,numpy as np
from scipy.interpolate import RBFInterpolator
from pathlib import Path
root=Path(__file__).resolve().parent
doc=json.load(open(root/'digitized.json'))
pts=[p for p in doc['points'] if p['kind']=='Ia']
train=[p for p in pts if p['split']=='train' and not(p['family']=='ul' and p['Vp']<150)]
held=[p for p in pts if p['split']=='holdout']
nom=json.load(open(root/'manufacturer-nominals.json'))
# Use physical screen as independent coordinate; its dimension is essential in knee.
def coords3(g,p,s):
 g,p,s=np.broadcast_arrays(g,p,s);r=s/250
 return np.column_stack(((g/r).ravel()/20,(p/r).ravel()/((p/r).ravel()+75)*2,np.log(r).ravel()))
xx=[];yy=[]
for q in train:
 xx.append(coords3(q['Vg'],q['Vp'],q['Vs'])[0]);yy.append(q['mA']/(q['Vs']/250)**1.5)
for p,s,g,ia,Is,gm,rp in nom['single_tube']:
 r=s/250
 for gg,pp,ii in [(g,p,ia),(g-.2,p,ia-.2*gm),(g+.2,p,ia+.2*gm),(g,p-5,ia-5000/rp),(g,p+5,ia+5000/rp)]:
  xx.append(coords3(gg,pp,s)[0]);yy.append(ii/r**1.5)
for q in nom['pair_zero_signal']:
 r=q['Vs']/250;xx.append(coords3(q['Vg'],q['Va'],q['Vs'])[0]);yy.append(q['Ia_mA']/2/r**1.5)
for s in [50,150,250,400,600]:
 for g in [-60,-40,-20,0,20]:
  xx.append(coords3(g*s/250,0,s)[0]);yy.append(0)
 for p in [20,100,300,700,1000]:
  xx.append(coords3(-70*s/250,p*s/250,s)[0]);yy.append(0)
X=np.array(xx);Y=np.log1p(np.maximum(yy,0))
Xu,inv=np.unique(X,axis=0,return_inverse=True);Yu=np.array([Y[inv==i].mean() for i in range(len(Xu))])
results=[]
for kernel in ['thin_plate_spline','cubic','linear']:
 result={'kernel':kernel,'nominal_points_are_calibration':True,'sets':{},'nominal':[]}
 rbf=RBFInterpolator(Xu,Yu,kernel=kernel,smoothing=1e-7)
 def f(g,p,s=250):
  g,p,s=np.broadcast_arrays(g,p,s);return np.maximum(np.expm1(rbf(coords3(g,p,s))),0).reshape(g.shape)*(s/250)**1.5
 print('KERNEL',kernel)
 for name,pp in [('train',train),('held',held)]:
  a=np.array([[q['Vg'],q['Vp'],q['Vs'],q['mA']] for q in pp]);pr=f(a[:,0],a[:,1],a[:,2]);err=pr-a[:,3];bad=abs(err)>np.maximum(.1*a[:,3],2)
  print(name,'fail',sum(bad),'maxnorm',max(abs(err)/np.maximum(.1*a[:,3],2)))
  result['sets'][name]={'count':len(pp),'failed':int(sum(bad)),'points':[dict(q,predicted_mA=float(pr[k]),error_mA=float(err[k]),limit_mA=float(max(.1*q['mA'],2)),pass_graphical=bool(not bad[k])) for k,q in enumerate(pp)]}
  for k in np.argsort(abs(err)/np.maximum(.1*a[:,3],2))[-7:]:print(pp[k]['family'],a[k,:3].round(2),round(a[k,3],3),round(pr[k],3))
 for p,s,g,ia,Is,gm,rp in nom['single_tube']:
  ni=float(f(g,p,s));ng=float((f(g+.001,p,s)-f(g-.001,p,s))/.002);nr=float(1000/((f(g,p+.01,s)-f(g,p-.01,s))/.02))
  print('nom',ni,ng,nr)
  result['nominal'].append({'Vp':p,'Vs':s,'Vg':g,'Ia_mA':ni,'gm_mS':ng,'rp_ohm':nr})
 results.append(result)

(root/'candidate-3d-results.json').write_text(json.dumps(results,indent=2))

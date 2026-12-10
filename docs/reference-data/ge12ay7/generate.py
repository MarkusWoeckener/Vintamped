"""Generate the GE12AY7 plate-current table; offline NumPy/SciPy only.
Source: GE12AY7, July1963 printing, page3 average curves dated1955-06-01.
Training and held-out point JSON carry original pixel coordinates.
Run from any cwd; validates interpolated float32 table before emitting header.
"""
from pathlib import Path
import json,numpy as np
from scipy.interpolate import PchipInterpolator,CubicHermiteSpline
from scipy.optimize import brentq
p=Path(__file__).parent
points=json.loads((p/'ge-points-reviewed.json').read_text())
extended=json.loads((p/'ge-top-extended.json').read_text())
train=[x for x in points if x['split']=='fit']+json.loads((p/'ge-lowcurrent-train.json').read_text())+[x for x in extended if x['ma']>4.5]
train += [dict(vg=0.,vp=(216-214)*200/1053,ma=.037940379403794036),dict(vg=-.5,vp=(224-214)*200/1053,ma=.037940379403794036)]
levels=sorted(set(x['ma'] for x in train))
contours={}
for lev in levels:
 rows=sorted([x for x in train if x['ma']==lev],key=lambda x:x['vg'])
 g=np.array([x['vg'] for x in rows]);v=np.array([x['vp'] for x in rows]);contours[lev]=(g,v,PchipInterpolator(g,v))
def atgrid(lev,vg):
 g,v,c=contours[lev]
 if vg<g[0]:return v[0]+(vg-g[0])*(v[1]-v[0])/(g[1]-g[0])
 if vg>g[-1]:return v[-1]+(vg-g[-1])*(v[-1]-v[-2])/(g[-1]-g[-2])
 return float(c(vg))
high_slope=(levels[-1]-levels[-2])/(atgrid(levels[-1],0)-atgrid(levels[-2],0))
v38=atgrid(levels[0],-8);tail_constant=v38*(v38/250-1)
def core(vg):
 vs=np.array([atgrid(l,vg) for l in levels]);ii=np.array(levels)
 # Geometry of the 10uA contour constrained by GE nominal -8V/250V.
 v10=vs[0]**2/(vs[0]+tail_constant)
 ii=np.array([lev*738/739+vp*21/(500*739) if lev>=1 else lev for lev,vp in zip(ii,vs)])
 return np.r_[0,v10,vs],np.r_[0,.01,ii]
def invert(vg,lev):
 vs,ii=core(vg);c=PchipInterpolator(vs,ii)
 return brentq(lambda v:float(c(v))-(lev*738/739+v*21/(500*739)),0,vs[-1])
extra={}
for lev in sorted(set(x['ma']for x in extended if x['vg']<=-6)):
 rows=sorted([x for x in extended if x['ma']==lev],key=lambda x:x['vg'])
 g=np.array([x['vg']for x in rows]+[-5.5]);v=np.array([x['vp']for x in rows]+[invert(-5.5,lev)])
 extra[lev]=(g,v,PchipInterpolator(g,v))
def expanded(vg):
 bounded=max(vg,-12);vs,ii=core(bounded)
 for lev,(g,v,c) in extra.items():
  if bounded>=-5.5:vp=invert(bounded,lev)
  elif bounded<g[0]:
   base=invert(bounded,lev);extrap=v[0]+(bounded-g[0])*(v[1]-v[0])/(g[1]-g[0]);t=max(0.,bounded-g[0]+1);w=t*t*(3-2*t);vp=base+w*(extrap-base)
  else:vp=float(c(bounded))
  vs=np.r_[vs,vp];ii=np.r_[ii,lev*738/739+vp*21/(500*739)]
 order=np.argsort(ii);vs,ii=vs[order],ii[order]
 # For very negative grids, translate the complete cutoff characteristic with mu44.
 if vg<-12:vs[1:]+=44*(-12-vg)
 if np.any(np.diff(vs)<=0):raise ValueError(('crossing',vg,vs,ii))
 return vs,ii

def generate():
 grids=np.linspace(-30,6,256);plates=np.linspace(0,500,256);table=[]
 def negative_row(vg):
  vs,ii=expanded(vg) if vg<=-6 else core(vg)
  c=PchipInterpolator(vs[2:],ii[2:])
  row=np.where(plates<=vs[-1],c(plates),ii[-1]+high_slope*(plates-vs[-1]))
  v10,v38=vs[1:3];i10,i38=ii[1:3];scale=(v38-v10)/np.log(i38/i10);d10=i10/scale;d38=float(c(v38,1))
  lower=CubicHermiteSpline([v10,v38],[i10,i38],[d10,d38]);power=d10*v10/i10
  row=np.where(plates<v38,lower(plates),row)
  row=np.where(plates<v10,i10*np.maximum(0,plates/v10)**power,row)
  return row
 zero=negative_row(0);minus=negative_row(-.05);positive_gm=np.maximum.accumulate(np.maximum(0,(zero-minus)/.05))
 for vg in grids:
  if vg>0:row=zero+vg*positive_gm
  elif -6<vg<-5.5:
   t=(vg+6)/.5;row=(1-t)*negative_row(-6)+t*negative_row(-5.5)
  else:row=negative_row(vg)
  table.append(row/1000)
 return np.array(table,dtype=np.float32)
table=generate()
def lookup(vg,vp):
 u=(vg+30)*255/36;v=vp*255/500;i=min(int(u),254);j=min(int(v),254);x=u-i;y=v-j
 return float((1-x)*((1-y)*float(table[i,j])+y*float(table[i,j+1]))+x*((1-y)*float(table[i+1,j])+y*float(table[i+1,j+1])))*1000
holdout=[x for x in points if x['split']=='holdout']+json.loads((p/'ge-lowcurrent-extra.json').read_text())
errors=[]
for q in holdout:
 target=q.get('ma_calibrated',q['ma']);val=lookup(q['vg'],q['vp']);errors.append(dict(**q,pred=val,err=val-target,relative=(val-target)/target))
nom=lookup(-4,250);gm=(lookup(-3.9999,250)-lookup(-4.0001,250))/.0002;gp=(lookup(-4,250.001)-lookup(-4,249.999))/.002
assert np.all(np.isfinite(table)) and np.min(table)>=0
assert np.all(table[:,0]==0)
assert np.min(np.diff(table,axis=0))>=0 and np.min(np.diff(table,axis=1))>=0
assert abs(nom/3-1)<=.05 and abs(gm/1.75-1)<=.1 and abs((1000/gp)/25000-1)<=.1
assert abs(lookup(-8,250)-.01)<=.01
assert all(abs(q['err'])<=max(.01,.1*q.get('ma_calibrated',q['ma']))for q in errors)
import hashlib,platform,scipy
report={'nominal_mA':nom,'gm_mS':gm,'rp_ohm':1000/gp,'cutoff_uA':lookup(-8,250)*1000,
 'holdout_count':len(errors),'holdout_max_relative_error':max(abs(q['relative'])for q in errors),
 'holdout_max_absolute_error_mA':max(abs(q['err'])for q in errors),
 'lowcurrent_max_absolute_error_uA':1000*max(abs(q['err'])for q in errors if q['ma']<.1),
 'minimum_grid_increment_A':float(np.min(np.diff(table,axis=0))),
 'minimum_plate_increment_A':float(np.min(np.diff(table,axis=1))),
 'high_current_continuation_mS':high_slope,'tail_contour_geometry_constant_V':tail_constant,
 'versions':{'python':platform.python_version(),'numpy':np.__version__,'scipy':scipy.__version__},
 'source_files':{f.name:hashlib.sha256(f.read_bytes()).hexdigest()for f in sorted(p.glob('ge-*.json'))},
 'holdout_points':errors}
report['all_source_points']=[dict(vg=q['vg'],vp=q['vp'],target_mA=q.get('ma_calibrated',q['ma']),predicted_mA=lookup(q['vg'],q['vp']))for q in points+extended+json.loads((p/'ge-lowcurrent-train.json').read_text())]
report['all_source_point_count']=len(report['all_source_points'])
report['all_source_max_relative_error']=max(abs(q['predicted_mA']/q['target_mA']-1)for q in report['all_source_points'])
report['all_source_outside_nominal_point_tolerance']=[q for q in report['all_source_points']if abs(q['predicted_mA']-q['target_mA'])>max(.01,.1*q['target_mA'])]
output=p.parents[2]/'src/dsp/wdf/DataSheet12AY7Table.h'
lines=['// Generated by docs/reference-data/ge12ay7/generate.py; do not edit.',
 '// GE12AY7 average plate curves. See adjacent reference README for limits.',
 '#pragma once','#include <array>','namespace dsp::wdf::data_sheet_12ay7 {',
 'inline constexpr std::array<std::array<float, 256>, 256> table = {{']
for row in table:
 lines.append('  {{')
 for start in range(0,256,8):lines.append('    '+', '.join(f'{float(x):.9e}f'for x in row[start:start+8])+',')
 lines.append('  }},')
lines+=['}};','} // namespace dsp::wdf::data_sheet_12ay7','']
output.write_text(chr(10).join(lines),encoding='utf-8')
report['header_sha256']=hashlib.sha256(output.read_bytes()).hexdigest()
(p/'validation.json').write_text(json.dumps(report,indent=2)+chr(10))
print(json.dumps({k:v for k,v in report.items()if k not in {'holdout_points','all_source_points','source_files'}},indent=2))
print('Generated',output)

"""Generate nominal GE12AX7 current table from independently sampled primary curves.
Offline only: Python/NumPy/SciPy. Runtime has no dependency besides the generated array.
"""
from pathlib import Path
import json,numpy as np
from scipy.interpolate import PchipInterpolator
p=Path(__file__).resolve().parent
points=json.loads((p/'ge12ax7-points.json').read_text())
extra=json.loads((p/'ge12ax7-extra.json').read_text())
train=[x for x in points+extra if x['split']=='fit']
levels=sorted(set(x['ma'] for x in train))
contours={}
for lev in levels:
 rows=sorted([x for x in train if x['ma']==lev],key=lambda x:x['vg'])
 g=np.array([x['vg']for x in rows]);v=np.array([x['vp']for x in rows])
 contours[lev]=(g,v,PchipInterpolator(g,v))
def contour(level,vg):
 g,v,c=contours[level]
 if vg<g[0]:return float(v[0]+(vg-g[0])*(v[1]-v[0])/(g[1]-g[0]))
 if vg>g[-1]:return float(v[-1]+(vg-g[-1])*(v[-1]-v[-2])/(g[-1]-g[-2]))
 return float(c(vg))
high_slope=(levels[-1]-levels[-2])/(contour(levels[-1],0)-contour(levels[-2],0))
def negative_row(vg,plates):
 bounded=max(vg,-5.)
 vs=np.array([contour(level,bounded)for level in levels])
 if vg<-5:vs+=100*(-5-vg)
 if np.min(vs)<=0 or np.any(np.diff(vs)<=0):raise ValueError(('crossing',vg,vs))
 ii=np.array(levels);curve=PchipInterpolator(vs,ii)
 row=curve(np.clip(plates,vs[0],vs[-1]))
 # Positive power tail matches first source-contour value and derivative.
 # Below the printed current range this is continuation, not measured data.
 power=float(curve(vs[0],1))*vs[0]/ii[0]
 row=np.where(plates<vs[0],ii[0]*np.maximum(0,plates/vs[0])**power,row)
 row=np.where(plates>vs[-1],ii[-1]+high_slope*(plates-vs[-1]),row)
 return row
def generate():
 grids=np.linspace(-30,6,256);plates=np.linspace(0,500,256)
 zero=negative_row(0,plates);minus=negative_row(-.05,plates)
 positive_gm=np.maximum.accumulate(np.maximum(0,(zero-minus)/.05))
 return np.array([(negative_row(g,plates)if g<=0 else zero+g*positive_gm)/1000
     for g in grids],dtype=np.float32)
raw_table=generate()
# Independently extended sub-0.207mA power tails can cross far below scan resolution.
# The least upper monotone envelope enforces increasing current with grid voltage.
# Max of plate-monotone rows stays plate-monotone. Bound and report the correction;
# do not silently alter manufacturer curves beyond their digitization uncertainty.
table=np.maximum.accumulate(raw_table,axis=0)
projection_A=float(np.max(table-raw_table))
assert projection_A<=20e-6
# Match the float reciprocal cell coordinates used by Triode2DLUT.
ug=float(np.float32(1)/np.float32(np.float32(36)/np.float32(255)))
up=float(np.float32(1)/np.float32(np.float32(500)/np.float32(255)))
def lookup_derivatives(vg,vp):
 u=(vg+30)*ug;v=vp*up
 i=min(max(int(u),0),254);j=min(max(int(v),0),254);x=u-i;y=v-j
 a,b,c,d=map(float,[table[i,j],table[i+1,j],table[i,j+1],table[i+1,j+1]])
 ia=(1-x)*(1-y)*a+x*(1-y)*b+(1-x)*y*c+x*y*d
 gm=((1-y)*(b-a)+y*(d-c))*ug
 gp=((1-x)*(c-a)+x*(d-b))*up
 return ia*1000,gm*1000,gp*1000
def lookup(vg,vp):return lookup_derivatives(vg,vp)[0]
hold=[x for x in points+extra if x['split']=='holdout']
errors=[dict(**q,pred=lookup(q['vg'],q['vp']),error_mA=lookup(q['vg'],q['vp'])-q['ma'])for q in hold]
nominal=[]
for vg,vp,ia,gm,rp in [(-1,100,.5,1.25,80000),(-2,250,1.2,1.6,62500)]:
 got,g,conductance=lookup_derivatives(vg,vp)
 r=1000/conductance
 nominal.append(dict(vg=vg,vp=vp,target=[ia,gm,rp],actual=[got,g,r],
     passed=bool(abs(got/ia-1)<=.05 and abs(g/gm-1)<=.1 and abs(r/rp-1)<=.1)))
report={'nominal':nominal,'holdout_count':len(hold),'holdout':errors,
 'holdout_max_relative':max(abs(q['error_mA']/q['ma'])for q in errors),
 'holdout_pass':all(abs(q['error_mA'])<=max(.02,.1*q['ma'])for q in errors),
 'finite_nonnegative':bool(np.all(np.isfinite(table))and np.min(table)>=0),
 'zero_at_zero_plate':bool(np.all(table[:,0]==0)),
 'min_grid_increment_A':float(np.min(np.diff(table,axis=0))),
 'min_plate_increment_A':float(np.min(np.diff(table,axis=1))),
 'high_current_continuation_mS':high_slope,
 'monotone_envelope_max_correction_uA':projection_A*1e6}
import hashlib,platform,scipy
report['holdout_original21_max_relative']=max(abs(q['error_mA']/q['ma'])for q in errors if q['y']!=744.)
report['low_current_holdout_max_error_uA']=1000*max(abs(q['error_mA'])for q in errors if q['y']==744.)
report['versions']={'python':platform.python_version(),'numpy':np.__version__,'scipy':scipy.__version__}
report['source_hashes']={f.name:hashlib.sha256(f.read_bytes()).hexdigest()for f in sorted(p.glob('ge12ax7-*.json')) if f.name!='validation.json'}
report['generator_sha256']=hashlib.sha256(Path(__file__).read_bytes()).hexdigest()
(p/'validation.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps({k:v for k,v in report.items()if k!='holdout'},indent=2))
assert all(q['passed']for q in nominal)
assert report['holdout_pass'] and report['finite_nonnegative'] and report['zero_at_zero_plate']
assert report['min_grid_increment_A']>=0 and report['min_plate_increment_A']>=0
out=p.parents[2]/'src/dsp/wdf/DataSheet12AX7Table.h'
lines=['// Generated by docs/reference-data/ge12ax7/generate.py; do not edit.',
 '// GE12AX7 average curves; read reference README for continuation and limits.',
 '#pragma once','#include <array>','namespace dsp::wdf::data_sheet_12ax7 {',
 'inline constexpr std::array<std::array<float,256>,256> table = {{']
for row in table:
 lines.append('  {{')
 for start in range(0,256,8):lines.append('    '+', '.join(f'{float(x):.9e}f'for x in row[start:start+8])+',')
 lines.append('  }},')
lines+=['}};','} // namespace dsp::wdf::data_sheet_12ax7','']
out.write_text('\n'.join(lines),encoding='utf-8')
print('Generated',out)

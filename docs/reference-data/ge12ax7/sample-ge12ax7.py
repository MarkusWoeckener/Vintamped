from pathlib import Path
from PIL import Image
from scipy.ndimage import binary_opening
import numpy as np,json,math,hashlib
p=Path(__file__).resolve().parent
image=p/'ge12ax7-3.png'
if not image.exists(): raise SystemExit(f'{image} missing: render page 3 of the GE PDF locally, see docs/reference-data/third-party-sources.md')
a=np.array(Image.open(image).convert('L'))<130
clean=a & ~binary_opening(a,structure=np.ones((1,35))) & ~binary_opening(a,structure=np.ones((35,1)))
# Visually labelled curves Ec=0,-0.5,-1,... except near-axis g0 omission at730.
# Rows640,560,400 are withheld from fitting. These selections precede fitting.
rows={730:(-.5,[389,462,542,618,698,771,849,913,985,1058]),700:(0,[356.5,415.13,492.23,570.36,648.87,729.67,805.64,880.86,954.92,1025.71]),640:(0,[389,463,543,623,702,784,864,938,1012]),600:(0,[412,488,569,649,729,810,891,970]),560:(0,[435,512,593,674,753,834,920]),520:(0,[455,534,614,696,777,858,944]),440:(0,[495,574,656,739,822]),400:(0,[515,592,676,759,841]),320:(0,[551,630,713,798])}
points=[]
for y,(start,seeds) in rows.items():
 weights=clean[y-4:y+5,:].sum(axis=0)
 for k,seed in enumerate(seeds):
  window=np.arange(round(seed)-6,round(seed)+7)
  x=float(np.average(window,weights=weights[window]))
  # Scan axes shear: left343 at197.5 ->346.5 at763.5; width805.5px.
  xzero=343+3.5*(y-197.5)/566
  vp=(x-xzero)*500/805.5
  ma=(763.5-y)*3.5/566
  vg=start-.5*k
  arg=600*(.01+vg/math.sqrt(300+vp*vp))
  e=vp/600*np.logaddexp(0,arg)
  model=2000*e**1.4/1060
  points.append(dict(vg=vg,vp=vp,ma=ma,x=x,y=y,split='holdout' if y in {640,560,400} else 'fit',vp_uncertainty_V=2.0,ia_uncertainty_mA=.02,old_analytical_ma=model,old_relative_error=model/ma-1))
(p/'ge12ax7-points.json').write_text(json.dumps(points,indent=2)+'\n')
metadata={'source':'https://www.r-type.org/pdfs/12ax7.pdf','document':'General Electric12AX7 ET-T509B June1953, page3 average plate characteristics','image_sha256':hashlib.sha256(image.read_bytes()).hexdigest(),'pdf_sha256':hashlib.sha256((p/'ge-12ax7.pdf').read_bytes()).hexdigest(),'axes':{'origin_top':[343,197.5],'origin_bottom':[346.5,763.5],'width_px':805.5,'height_px':566,'voltage_span':500,'current_span_mA':3.5},'uncertainty':'Conservative visual/digitization estimates2V horizontal,0.02mA vertical, not manufacturer tolerance. Morphological grid removal locates centers only; curve identities manually selected from visible labels. Labels/endpoints and merged zero-current axis are omitted. No fitted model used to choose points.','points':len(points),'fit':sum(x['split']=='fit' for x in points),'holdout':sum(x['split']=='holdout' for x in points),'nominal_points_page1':[{'vp':100,'vg':-1,'ma':.5,'gm_mS':1.25,'rp_ohm':80000,'mu':100},{'vp':250,'vg':-2,'ma':1.2,'gm_mS':1.6,'rp_ohm':62500,'mu':100}]}
(p/'ge12ax7-points-meta.json').write_text(json.dumps(metadata,indent=2)+'\n')
print('points',len(points),'fit',metadata['fit'],'holdout',metadata['holdout'])
for vg in [-1,-2,-3]:
 q=[x for x in points if x['vg']==vg]
 print(vg,[(round(x['vp'],2),round(x['ma'],3),round(x['old_analytical_ma'],3)) for x in q])

from pathlib import Path
import numpy as np,json
from PIL import Image
from scipy.ndimage import binary_opening
p=Path(__file__).parent
im=np.array(Image.open(p/'gz34-p3.png').convert('L'))
b=im<150
b&=~binary_opening(b,structure=np.ones((18,1)))
b&=~binary_opening(b,structure=np.ones((1,18)))
# Page3 raster axes: plate V=0 at x114.5, V=30 at451.5;
# current0 at y725.5, 800mA at277.5. +/-2px line-reading uncertainty.
pts=[]
for v in [3,5,7,10,13,16,20,24,28,32]:
 x=114.5+v*337/30;y=725.5-.004*v**1.5*560
 ys,xs=np.nonzero(b[max(0,int(y)-12):int(y)+13,int(x)-2:int(x)+3]);
 ys=ys+max(0,int(y)-12);vals=(725.5-ys)/560
 current=float(np.median(vals));pts.append(dict(v=v,current_A=current,pixel_x=x,pixel_y=float(np.median(ys)),set='fit' if v in [5,13,20,28] else 'holdout'))
fit=[q for q in pts if q['set']=='fit'];k=sum(q['v']**1.5*q['current_A'] for q in fit)/sum(q['v']**3 for q in fit)
for q in pts:q['predicted_A']=k*q['v']**1.5;q['error_A']=q['predicted_A']-q['current_A']
r=dict(axis=dict(x0=114.5,x30=451.5,y0=725.5,y800mA=277.5),uncertainty_pixels=2,coefficient=k,points=pts)
(p/'gz34-digitized.json').write_text(json.dumps(r,indent=2));print(json.dumps(r,indent=2))

import numpy as np,json,csv
from pathlib import Path
import matplotlib.pyplot as plt
root=Path('D:/DevProjects/WDFGuitarRig/docs/reference-data/bassman-cabinet');work=Path('work/bassman-20261101/cabinet')
data=np.loadtxt(root/'jensen-p10q-8ohm-response.csv',delimiter=',',skiprows=1);ref=np.interp(np.log(1000),np.log(data[:,0]),data[:,1]);freq=np.geomspace(40,18000,1200);target=np.interp(np.log(freq),np.log(data[:,0]),data[:,1])-ref
fig,ax=plt.subplots(figsize=(11,5));ax.semilogx(freq,target,color='black',lw=2,label='Jensen source target, normalized at 1 kHz');results=[];responses=[]
for rate in [44100,48000,96000]:
 h=np.fromfile(work/f'ir-{rate}.f32',dtype='<f4').astype(float)
 # Independent direct DTFT at exact validation frequencies, not interpolation of FFT bins.
 actual=np.abs(np.exp(-2j*np.pi*np.outer(freq,np.arange(len(h)))/rate)@h);db=20*np.log10(actual);error=abs(db-target);main=(freq>=80)&(freq<=8000);band=(freq>=3000)&(freq<=4000)
 at1k=abs(np.exp(-2j*np.pi*1000*np.arange(len(h))/rate)@h)
 tail=h[int(len(h)*.8):];tail_db=10*np.log10(np.sum(tail*tail)/np.sum(h*h))
 result=dict(rate=rate,samples=len(h),max_error_db_80_8000=float(max(error[main])),max_error_db_40_18000=float(max(error)),max_error_db_3000_4000=float(max(error[band])),one_khz_gain_db=float(20*np.log10(at1k)),last20percent_energy_db=float(tail_db),passed=bool(max(error[main])<=.5 and max(error)<=1 and max(error[band])<=.5 and abs(20*np.log10(at1k))<.001))
 results.append(result);responses.append(db);ax.semilogx(freq,db,lw=.9,label=f'{rate} Hz generated IR')
spread=np.ptp(responses,axis=0);results.append(dict(max_rate_spread_db_80_8000=float(max(spread[main])),pass_rate_spread=bool(max(spread[main])<=.5)))
ax.set(xlabel='Frequency / Hz',ylabel='Relative response / dB',xlim=(40,18000),title='Bassman cabinet proxy: actual C++ IR versus Jensen P10Q source');ax.grid(True,which='both');ax.legend();fig.tight_layout();fig.savefig(work/'validated-response.png',dpi=160)
(work/'response-validation.json').write_text(json.dumps(results,indent=2));print(json.dumps(results,indent=2));assert all(q.get('passed',q.get('pass_rate_spread')) for q in results)

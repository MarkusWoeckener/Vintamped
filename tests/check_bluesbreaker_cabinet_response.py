import numpy as np,json
from pathlib import Path
import sys
p=Path(sys.argv[1])
ref=np.loadtxt(Path(__file__).resolve().parents[1]/'docs/reference-data/celestion-blue-response.csv',delimiter=',',skiprows=1)
f=np.array([80,100,200,500,1000,2000,2500,3500,4000,5000,8000,10000.])
def target(f):return np.interp(np.log(f),np.log(ref[:,0]),ref[:,1])+20*np.log10(f/np.hypot(f,100))
db=target(f)-target(1000);results=[]
for rate in [44100,48000,96000,192000]:
 h=np.loadtxt(p/f'cab-{rate}.csv',delimiter=',',skiprows=1)[:,0]
 H=np.exp(-2j*np.pi*f[:,None]*np.arange(len(h))/rate)@h
 actual=20*np.log10(np.abs(H));err=actual-db
 results.append(dict(rate=rate,max_error_db=float(max(abs(err))),points=[dict(hz=float(a),expected_db=float(b),actual_db=float(c),error_db=float(d))for a,b,c,d in zip(f,db,actual,err)]))
(p/'cabinet-response.json').write_text(json.dumps(results,indent=2))
print([(x['rate'],x['max_error_db'])for x in results]);assert all(x['max_error_db']<1.5 for x in results)

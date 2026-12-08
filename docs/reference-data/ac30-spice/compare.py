import numpy as np,sys
tag=sys.argv[1]
c=np.loadtxt(f"cpp{tag}.txt",comments="#")
s=np.loadtxt(f"sp{tag}.txt")
t=c[:,0]
def si(col): return np.interp(t,s[:,0],s[:,col])
vsS=si(1);keS=si(3);u1S=si(5)
vsC=c[:,1];keC=c[:,2];u1C=c[:,4]
m=t>0.5
def st(v): return np.max(np.abs(v[m])),np.sqrt(np.mean(v[m]**2))
print("vs peak/rms cpp %.2f/%.2f spice %.2f/%.2f"%(*st(vsC),*st(vsS)))
print("vs diff rms %.3f V (%.2f%% of rms)"%(np.sqrt(np.mean((vsC-vsS)[m]**2)),100*np.sqrt(np.mean((vsC-vsS)[m]**2))/st(vsS)[1]))
print("KE mean cpp %.3f spice %.3f; U1 min cpp %.2f spice %.2f"%(keC[m].mean(),keS[m].mean(),u1C[m].min(),u1S[m].min()))
# dead zone: |vs| < 2% of peak
for nm,v in (("cpp",vsC),("spice",vsS)):
  pk=np.max(np.abs(v[m])); print(nm,"near-zero(<5%% peak) %.1f%%"%(100*np.mean(np.abs(v[m])<0.05*pk)))

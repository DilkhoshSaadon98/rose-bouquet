"""Soft music-box waltz, synthesised - no samples."""
import numpy as np, wave
R=44100; D=16.0; N=int(R*D); L=np.zeros((N+R*4,2))
rng=np.random.default_rng(2)
hz=lambda m:440*2**((m-69)/12)
def note(t,m,g,dec,pan,soft=0):
    n=int(R*min(dec*4,6)); x=np.arange(n)/R; f=hz(m)
    y=sum(a*np.sin(2*np.pi*f*k*x)*np.exp(-x*k**.7/dec) for k,a in ((1,1),(2,.32),(3,.10),(5.4,.05*(1-soft))))
    y*=np.minimum(x/(.004+.03*soft),1)*g; i=int(t*R); e=min(len(L),i+n); y=y[:e-i]
    L[i:e,0]+=y*(1-pan); L[i:e,1]+=y*pan
def pad(t,ms,d,g):
    x=np.arange(int(R*d))/R; env=np.sin(np.pi*np.clip(x/d,0,1))**.7*g; i=int(t*R); e=min(len(L),i+len(x))
    for m in ms:
        for c,det in ((0,.9985),(1,1.0015)):
            y=(np.sin(2*np.pi*hz(m)*det*x)+.25*np.sin(4*np.pi*hz(m)*det*x))*env; L[i:e,c]+=y[:e-i]
B=.40; bar=B*5                       # 8 bars of 2 s
ch=[(50,[62,66,69,73]),(47,[62,66,71,74]),(43,[62,67,71,74]),(45,[61,64,69,73]),
    (50,[62,66,69,74]),(43,[62,67,71,76]),(45,[64,69,73,76]),(50,[66,69,74,78])]
mel=[(0,78),(2,76),(3,74),(5,78),(8,73),(10,79),(12,78),(13,76),(15,76),(18,73),(20,81),(21,79),(22,78),(25,79),(27,83),(28,81),(30,81),(32,79),(33,76),(35,78),(37,81),(38,86)]
for b,(r,c) in enumerate(ch):
    t=b*bar; g=.6+.4*min(1,b/4)
    pad(t-.3 if b else 0,[r,r+12]+c[:3],bar+1.0,.022*g); note(t,r,.16*g,1.6,.5,1)
    for k in range(10):
        if b<7 or k<5: note(t+k*B/2+rng.normal(0,.006),c[[0,2,1,3,2,1,3,2,1,2][k]]+12*(b>=4 and k%4==3),.050*g*rng.uniform(.8,1.1),.55,.32+.36*(k%2))
for b,m in mel: note(b*B+rng.normal(0,.006),m+0,.15,.95,.5+rng.uniform(-.1,.1))
for k in range(14): note(5+k*.27,86+[0,2,4,7,9,12,14][k%7],.012,.5,rng.random())   # shimmer as roses open
n=int(R*2.6); ir=rng.normal(size=(n,2))*np.exp(-np.arange(n)/R/.55)[:,None]; ir[:int(.012*R)]=0
ir=np.apply_along_axis(lambda v:np.convolve(v,np.ones(9)/9,'same'),0,ir); ir/=np.sqrt((ir**2).sum(0))
M=2**21; wet=np.fft.irfft(np.fft.rfft(L,M,axis=0)*np.fft.rfft(ir,M,axis=0),M,axis=0)[:N]
o=L[:N]+wet*.42; o*=np.minimum(1,(D-np.arange(N)/R)/1.4)[:,None]**1.2; o=np.tanh(o/np.abs(o).max()*1.15)*.80
w=wave.open('music.wav','wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(R); w.writeframes((o*32767).astype('<i2').tobytes())

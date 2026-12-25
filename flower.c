// flower.c - a rose, written letter by letter, that becomes a bouquet
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 1080
#define H 1920
#define STAGE 1440          // the rest is the live source panel
#define FPS 30
#define DURATION 16.0f
#define PETALS 36
#define ROSES 9
#define PI 3.14159265f

typedef struct { float x, y, z; } V;
static V v3(float x, float y, float z) { return (V){x, y, z}; }
static V add(V a, V b) { return v3(a.x+b.x, a.y+b.y, a.z+b.z); }
static V sub(V a, V b) { return v3(a.x-b.x, a.y-b.y, a.z-b.z); }
static V mul(V a, float s) { return v3(a.x*s, a.y*s, a.z*s); }
static float dot(V a, V b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static V cross(V a, V b) { return v3(a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x); }
static V norm(V a) { return mul(a, 1.f/sqrtf(dot(a, a)+1e-12f)); }
static V mix(V a, V b, float t) { return add(a, mul(sub(b, a), t)); }
static float clamp(float x, float a, float b) { return x<a?a:x>b?b:x; }
static float lerp(float a, float b, float t) { return a+(b-a)*t; }
static float ease(float a, float b, float x) {
    float t = clamp((x-a)/(b-a), 0, 1); return t*t*t*(t*(t*6-15)+10); }
static float outc(float a, float b, float x) {
    float t = 1-clamp((x-a)/(b-a), 0, 1); return 1-t*t*t; }
static float hash(int n) {
    unsigned x = (unsigned)n*2654435761u; x ^= x>>15; x *= 2246822519u; x ^= x>>13;
    x *= 3266489917u; x ^= x>>16; return (x & 0xffffff)/16777216.f; }

// ---- palette -------------------------------------------------
static const V CORE  = {.93f,.02f,.46f}, MID  = {1.f,.13f,.54f};
static const V OUTER = {1.f,.36f,.68f},  RIM  = {1.f,.70f,.86f};
static const V DEEP  = {.24f,.01f,.13f}, AURA = {.46f,.02f,.26f};
static const V LEAF0 = {.02f,.15f,.10f}, LEAF1 = {.14f,.46f,.32f};
static const V SILK0 = {.66f,.44f,.46f}, SILK1 = {1.f,.90f,.88f};
static const V PAPER0= {.36f,.14f,.24f}, PAPER1= {1.f,.80f,.87f};

// ---- frame buffers -------------------------------------------
static float img[H*W*3], zb[STAGE*W];
#define QW (W/4)
#define QH (H/4)
static float qa[QH*QW*3], qb[QH*QW*3], tmp[QH*QW*3], zq[QH*QW], zs[QH*QW], occ[QH*QW];

typedef struct { float x, y, z, size, ang, a; V c; unsigned char ch; } Glyph;
static Glyph *gl; static int ng, capg;
static void glyph(Glyph g) {
    if (ng == capg) { capg = capg ? capg*2 : 1<<18; gl = realloc(gl, capg*sizeof *gl); }
    gl[ng++] = g; }

// ---- camera --------------------------------------------------
static float T, zoom, cyaw, syaw, cpit, spit, camx, camy; static V target;
#define DIST 10.f
static V view(V p) {
    p = sub(p, target);
    float x = p.x*cyaw + p.z*syaw, z = -p.x*syaw + p.z*cyaw;
    return v3(x, p.y*cpit - z*spit, p.y*spit + z*cpit); }
static V screen(V p) {                       // x, y in pixels, z towards the viewer
    V q = view(p); float k = zoom*DIST/(DIST-q.z);
    return v3(camx+q.x*k, camy-q.y*k, q.z); }

// ---- letters -------------------------------------------------
static const char WORDS[] = "gulwardroselovebloomheart";
static const int MIP[9] = {96,68,48,34,24,17,12,8,6};
static float *atlas[9];
static void stamp(const Glyph *g, int hmax) {
    float s = g->size*1.45f; if (s < 2.2f || g->a < .01f) return;
    int m = 0; while (m < 8 && MIP[m+1] >= s) m++;
    int n = MIP[m]; const float *A = atlas[m] + (g->ch-'a')*n*n;
    float c = cosf(g->ang)*n/s, d = sinf(g->ang)*n/s, r = s*.62f;
    int x0 = ceilf(g->x-r), x1 = floorf(g->x+r), y0 = ceilf(g->y-r), y1 = floorf(g->y+r);
    if (x0<0) x0=0; if (y0<0) y0=0; if (x1>=W) x1=W-1; if (y1>=hmax) y1=hmax-1;
    for (int y=y0; y<=y1; y++) for (int x=x0; x<=x1; x++) {
        float dx = x-g->x, dy = y-g->y;
        float u = dx*c+dy*d+n*.5f-.5f, v = -dx*d+dy*c+n*.5f-.5f;
        if (u<0||v<0||u>=n-1||v>=n-1) continue;
        int i=u, j=v; float fu=u-i, fv=v-j; const float *p=A+j*n+i;
        float a = ((p[0]*(1-fu)+p[1]*fu)*(1-fv) + (p[n]*(1-fu)+p[n+1]*fu)*fv)*g->a;
        float *o = img+(y*W+x)*3;
        o[0]+=(g->c.x-o[0])*a; o[1]+=(g->c.y-o[1])*a; o[2]+=(g->c.z-o[2])*a;
    }
}

// ---- a surface patch: mesh for depth, letters for looks ------
#define MU 30
#define MV 30
typedef struct { V p[MV][MU], c[MV][MU]; float body, ao[MV][MU]; } Mesh;
static V light;
static void triangle(V a, V b, V c, V ca, V cb, V cc, float solid) {
    float ar = (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x); if (fabsf(ar)<1e-6f) return;
    int x0=floorf(fminf(a.x,fminf(b.x,c.x))), x1=ceilf(fmaxf(a.x,fmaxf(b.x,c.x)));
    int y0=floorf(fminf(a.y,fminf(b.y,c.y))), y1=ceilf(fmaxf(a.y,fmaxf(b.y,c.y)));
    if (x0<0) x0=0; if (y0<0) y0=0; if (x1>=W) x1=W-1; if (y1>=STAGE) y1=STAGE-1;
    float inv=1/ar;
    for (int y=y0;y<=y1;y++) for (int x=x0;x<=x1;x++) {
        float w1=((x-a.x)*(c.y-a.y)-(y-a.y)*(c.x-a.x))*inv;
        float w2=((b.x-a.x)*(y-a.y)-(b.y-a.y)*(x-a.x))*inv, w0=1-w1-w2;
        if (w0<-.001f||w1<-.001f||w2<-.001f) continue;
        float z=w0*a.z+w1*b.z+w2*c.z; int k=y*W+x;
        if (z<=zb[k]) continue;
        zb[k]=z; float *o=img+k*3;
        o[0]=lerp(o[0],w0*ca.x+w1*cb.x+w2*cc.x,solid);
        o[1]=lerp(o[1],w0*ca.y+w1*cb.y+w2*cc.y,solid);
        o[2]=lerp(o[2],w0*ca.z+w1*cb.z+w2*cc.z,solid);
    }
}
static V bil(V m[MV][MU], float u, float v) {
    float x=u*(MU-1), y=v*(MV-1); int i=x, j=y; if(i>MU-2)i=MU-2; if(j>MV-2)j=MV-2;
    return mix(mix(m[j][i],m[j][i+1],x-i), mix(m[j+1][i],m[j+1][i+1],x-i), y-j); }

// fly: 0..1 progress of letters gathering; r0..r1: revealed range of v
static void surface(Mesh *m, int cols, int rows, float cell, int seed, float fly,
                    V home, float r0, float r1, float twinkle) {
    static V s[MV][MU], lit[MV][MU], body[MV][MU];
    float solid = ease(.72f, 1.f, fly);
    for (int j=0;j<MV;j++) for (int i=0;i<MU;i++) s[j][i]=screen(m->p[j][i]);
    for (int j=0;j<MV;j++) for (int i=0;i<MU;i++) {
        int i0=i?i-1:0,i1=i<MU-1?i+1:i,j0=j?j-1:0,j1=j<MV-1?j+1:j;
        V n=norm(cross(sub(m->p[j][i1],m->p[j][i0]),sub(m->p[j1][i],m->p[j0][i])));
        V q=view(add(m->p[j][i],n)), o=view(m->p[j][i]); if (q.z<o.z) n=mul(n,-1);
        float d=clamp(dot(n,light)*.62f+.38f,0,1);
        float sh=m->ao[j][i]*(.20f+.98f*d*sqrtf(d));
        V hv=norm(add(light,v3(0,.15f,1))); float sp=powf(clamp(dot(n,hv),0,1),22)*.28f*m->ao[j][i];
        lit[j][i]=add(mul(m->c[j][i],sh),mul(mix(m->c[j][i],v3(1,1,1),.35f),sp));
        body[j][i]=mul(lit[j][i],m->body);
    }
    if (solid>.02f) for (int j=0;j<MV-1;j++) {
        float v=(j+.5f)/(MV-1); if (v<r0||v>r1) continue;
        for (int i=0;i<MU-1;i++) {
            triangle(s[j][i],s[j][i+1],s[j+1][i],body[j][i],body[j][i+1],body[j+1][i],solid);
            triangle(s[j][i+1],s[j+1][i+1],s[j+1][i],body[j][i+1],body[j+1][i+1],body[j+1][i],solid);
        }
    }
    int L=sizeof(WORDS)-1;
    for (int r=0;r<rows;r++) for (int c=0;c<cols;c++) {
        float u=(c+.5f)/cols, v=(r+.85f)/rows; if (v<r0||v>r1) continue;
        int id=seed*7919+r*131+c;
        V p=bil(s,u,v), a=bil(s,fmaxf(u-.5f/cols,0),v), b=bil(s,fminf(u+.5f/cols,1),v);
        float k=zoom*DIST/(DIST-p.z), dx=b.x-a.x, dy=b.y-a.y, w=sqrtf(dx*dx+dy*dy);
        float ang=atan2f(dy,dx); if (ang>PI/2) ang-=PI; if (ang<-PI/2) ang+=PI;
        V col=bil(lit,u,v); float al=1, e=1;
        if (fly<1) {
            float d=hash(id)*.42f; e=outc(d,d+.55f,fly);
            float th=hash(id+1)*2*PI+(1-e)*2.4f, ph=hash(id+2)*2-1, R=1.1f+2.3f*hash(id+3);
            V far=add(home,v3(cosf(th)*R,ph*R*.9f,sinf(th)*R*.8f));
            V q=screen(far); float bend=sinf(e*PI)*70*(hash(id+4)-.5f);
            p=v3(lerp(q.x,p.x,e)+bend,lerp(q.y,p.y,e)-bend*.6f,lerp(q.z,p.z,e));
            al=clamp((fly-d*.55f)*6,0,1)*lerp(.55f,1,e); ang=lerp(th-PI,ang,e);
        }
        if (twinkle>0) { float t=sinf(T*(1.6f+2*hash(id+5))+hash(id+6)*40);
            col=mul(col,1+twinkle*powf(fmaxf(t,0),24)); }
        if (p.x<-20||p.x>W+20||p.y<-20||p.y>STAGE+10) continue;
        glyph((Glyph){p.x,p.y,p.z, cell*k*1.22f*clamp(.35f+.75f*w/(cell*k),.6f,1.05f),
              ang*.85f, e<1?-al:al, col, WORDS[(c+r*7+seed)%L]});
    }
}

// ---- the rose ------------------------------------------------
// Each petal bends along its length: bulge, rise, then a rolled lip.
static void rose(V c, V axis, float size, float open, int seed, float fly) {
    static Mesh m; axis=norm(axis);
    V a=norm(cross(v3(0,1,.02f),axis)), b=cross(axis,a);
    for (int i=0;i<PETALS;i++) {
        float t=i/(PETALS-1.f), tt=powf(t,.92f);
        float o=ease(0,1,clamp(open*1.5f-.5f*(1-t),0,1));          // outer petals first
        float breathe=.012f*sinf(T*1.1f+i*.7f+seed);
        float th=i*2.39996f+hash(seed*91+i)*.35f+seed-(1-o)*.7f;
        float a0=lerp(.30f+.25f*t, .45f+1.02f*t, o);
        float a1=lerp(-.12f-.08f*t, -.20f+1.44f*powf(tt,1.05f), o)+breathe;
        float a2=lerp(-.30f, .05f+1.95f*powf(tt,.9f), o)+breathe*2;
        float len=(.52f+.58f*tt)*size, f1=hash(seed+i*3)*6.28f, f2=hash(seed+i*5)*6.28f;
        float sn[MV], cs[MV]; sn[0]=cs[0]=0;
        for (int j=1;j<MV;j++) { float v=(j-.5f)/(MV-1);
            float an=lerp(lerp(a0,a1,ease(0,.45f,v)),a2,ease(.58f,1.08f,v));
            sn[j]=sn[j-1]+sinf(an)/(MV-1); cs[j]=cs[j-1]+cosf(an)/(MV-1); }
        V tint=t<.38f?mix(CORE,MID,t/.38f*.75f):mix(mix(CORE,MID,.75f),OUTER,clamp((t-.38f)/.45f,0,1));
        m.body=lerp(.72f,.30f,clamp((t-.12f)*2.0f,0,1));
        for (int j=0;j<MV;j++) for (int k=0;k<MU;k++) {
            float v=j/(MV-1.f), u=k/(MU-1.f)*2-1, au=fabsf(u);
            float reach=1-.20f*powf(au,3)+.05f*expf(-u*u*30)*t+.030f*sinf(4*u+f1)*t;
            float r=(.03f+.07f*t)*size+sn[j]*len*reach*(1+.05f*u), h=cs[j]*len*reach;
            float rf=ease(.45f,1,v)*t*o*size;
            h+=rf*(.050f*sinf(7*u+f2)+.018f*sinf(15*u+f1))+.30f*size*powf(1-t,1.4f);
            r+=rf*.022f*sinf(11*u+f1);
            float half=lerp(1.35f,.80f,tt)*(.60f+.40f*sinf(PI*clamp(.10f+.60f*v,0,1)));
            float q=th+u*half;
            m.p[j][k]=add(c,add(add(mul(a,r*cosf(q)),mul(b,r*sinf(q))),mul(axis,h)));
            float lip=ease(.70f,1,v)*.8f+ease(.80f,1,au)*.2f*v;
            m.c[j][k]=mix(mix(mix(tint,DEEP,.35f+.65f*o),tint,ease(-.10f,.62f,v)),RIM,lip*(.08f+.60f*t));
            m.ao[j][k]=lerp(lerp(1.0f,.24f+.30f*(1-t),o),lerp(1.45f,1.10f,o),ease(.10f,.92f,v));
        }
        int cols=24+30*tt, rows=22+13*tt;
        surface(&m,cols,rows,.0272f*size*(.85f+.15f*t),seed*50+i,fly,c,-1,2,.5f);
    }
}
static void leaf(V p, V d, float len, float wid, float grow, int seed) {
    static Mesh m; if (grow<.02f) return; d=norm(d); len*=grow; wid*=grow; m.body=.45f;
    V s=norm(cross(d,v3(0,.35f,1))), n=cross(s,d);
    for (int j=0;j<MV;j++) for (int k=0;k<MU;k++) {
        float v=j/(MV-1.f), u=k/(MU-1.f)*2-1, w=wid*powf(sinf(PI*powf(v,.8f)),.9f);
        m.p[j][k]=add(p,add(add(mul(d,v*len),mul(s,u*w)),
            mul(n,.35f*fabsf(u)*w-.28f*len*v*v+.03f*len*sinf(T*1.2f+seed)*v)));
        float vein=expf(-u*u*90)+.5f*(sinf(24*(v-.3f*fabsf(u)))>.8f);
        m.c[j][k]=mix(LEAF0,LEAF1,.35f+.4f*vein+.35f*u*u*u*u); m.ao[j][k]=.45f+.6f*v; }
    surface(&m,17,26,.032f,seed,1,p,-1,2,0);
}

// ---- wrapping, stems, silk bow -------------------------------
#define TIE_Y -2.42f
static void paper(float show) {
    static Mesh m; if (show<=0) return;
    const int N=10;                                       // panels round the cone
    for (int part=0;part<3;part++) for (int s=0;s<N;s++) {
        m.body=part==1?.34f:.30f;
        for (int j=0;j<MV;j++) for (int k=0;k<MU;k++) {
            float v=j/(MV-1.f), a=(s+k/(MU-1.f))/N*2*PI, f=.5f+.5f*sinf(a), y,r;
            float fold=.5f+.5f*sinf(a*(part==2?16:18)+part*1.3f);
            if (part<2) {                                 // two ruffled sheets, rim at v=0
                float top=lerp(-.10f,-1.22f-.26f*part,powf(f,.7f))+.07f*sinf(5*a+part*2)+.03f*sinf(13*a);
                y=lerp(top,TIE_Y,v);
                r=lerp(1.66f-.10f*part,.20f,powf(v,.80f))*(1+.03f*part);
                r*=1+(.05f+.14f*v)*(fold-.5f); r+=.12f*ease(.16f,0,v);
            } else { y=TIE_Y-v*(1.10f+.05f*sinf(7*a)); r=(.20f+.34f*powf(v,.8f))*(1+.24f*(fold-.5f)); }
            m.p[j][k]=v3(r*cosf(a),y,r*.85f*sinf(a)+.25f);
            float edge=part<2?ease(.05f,.02f,v):ease(.95f,.98f,v);
            m.c[j][k]=mix(PAPER0,PAPER1,clamp(.02f+.85f*fold*fold+.7f*edge,0,1));
            m.ao[j][k]=part<2?lerp(2.5f,1.9f,v)*(.42f+.58f*f):1.1f+.5f*v;
        }
        float a=clamp(part<2?show*1.6f:show*2.4f-1.4f,0,1);
        if (a>0) surface(&m,part==2?14:30,part==2?30:44,.033f,900+part*40+s,1,v3(0,0,0),-1,a>=1?2:a,.6f);
    }
}
static void band(V (*curve)(float,int), V (*side)(float,int), int id, float w, float show) {
    static Mesh m; if (show<=0) return; m.body=.42f;
    for (int seg=0;seg<3;seg++) {
        for (int j=0;j<MV;j++) for (int k=0;k<MU;k++) {
            float s=(seg+j/(MV-1.f))/3, u=k/(MU-1.f)*2-1; V p=curve(s,id);
            m.p[j][k]=add(p,mul(side(s,id),u*w));
            float hem=ease(.72f,.86f,fabsf(u));
            m.c[j][k]=mix(SILK0,SILK1,.45f+.30f*cosf(s*10+id)+.45f*hem); m.ao[j][k]=1.55f; }
        float hi=show*3-seg; if (hi<=0) break;
        surface(&m,11,26,.029f,1300+id*10+seg,1,v3(0,0,0),-1,hi>=1?2:hi,1.8f);
    }
}
static V loop(float s, int id) {
    float x=id&1?1:-1, big=id<2;
    return v3(x*(big?1.02f:.72f)*powf(sinf(PI*s),.85f), TIE_Y+(big?.30f:.23f)*sinf(2*PI*s)
        +(big?.24f:-.16f)*sinf(PI*s)+.012f*sinf(T*1.5f+id)*sinf(PI*s), .62f+(big?0:.10f)+.16f*sinf(PI*s)); }
static V loops(float s, int id) { float x=id&1?1:-1;
    return norm(v3(.22f*x*cosf(PI*s),.74f,.66f)); }
static V tail(float s, int id) { float x=id&1?1:-1, w=.035f*sinf(T*1.4f+id*2+s*4)*s;
    return v3(x*(.05f+.55f*powf(s,1.2f)+.07f*sinf(5.5f*s))+w,TIE_Y-1.14f*s,.76f+.08f*sinf(7*s)); }
static V tails(float s, int id) { float x=id&1?1:-1; return norm(v3(1,.30f*x,.45f*cosf(7*s+T*.8f))); }
static void knot(float g) {
    static Mesh m; if (g<=.02f) return; m.body=.45f;
    for (int j=0;j<MV;j++) for (int k=0;k<MU;k++) {
        float b=j/(MV-1.f)*PI, a=k/(MU-1.f)*2*PI;
        m.p[j][k]=v3(g*.17f*cosf(a)*sinf(b),TIE_Y+g*.17f*cosf(b),.78f+g*.13f*sinf(a)*sinf(b));
        m.c[j][k]=mix(SILK0,SILK1,.55f+.45f*sinf(8*a)); m.ao[j][k]=1; }
    surface(&m,30,14,.028f,1700,1,v3(0,0,0),-1,2,1.8f);
}

// ---- soft focus petals drifting past -------------------------
static void petal(float x, float y, float size, float rot, float tilt, float roll, V tint, float al, float *q) {
    float cr=cosf(rot), sr=sinf(rot), ct=cosf(tilt), st=sinf(tilt), cl=cosf(roll), sl=sinf(roll);
    int n=q?7:size/7; V nn=norm(v3(sl*.6f,st,.5f)); (void)nn;
    for (int j=-n;j<=n;j++) for (int i=-n;i<=n;i++) {
        float u=i/(float)n, v=j/(float)n; if (u*u*(1.15f+.55f*v)+v*v>1) continue;
        float X=u, Y=v, Z=.55f*(u*u+v*v*.6f)-.2f;
        float y1=Y*ct-Z*st, z1=Y*st+Z*ct, x1=X*cl+z1*sl, z2=-X*sl+z1*cl;
        float sx=x+(x1*cr-y1*sr)*size, sy=y+(x1*sr+y1*cr)*size;
        float sh=clamp(.55f+.55f*z2-.25f*y1,.15f,1.2f); V c=mul(mix(tint,RIM,.25f+.3f*v),sh);
        if (q) { int a=sx/4, b=sy/4, R=size/14+1;
            for (int yy=b-R;yy<=b+R;yy++) for (int xx=a-R;xx<=a+R;xx++) {
                if (xx<0||yy<0||xx>=QW||yy>=STAGE/4) continue; float *o=q+(yy*QW+xx)*3;
                o[0]=lerp(o[0],c.x,.5f*al); o[1]=lerp(o[1],c.y,.5f*al); o[2]=lerp(o[2],c.z,.5f*al); }
        } else { Glyph g={sx,sy,0,10.5f,rot*.3f,al,c,WORDS[(i*3+j*7+700)%(sizeof(WORDS)-1)]}; stamp(&g,STAGE); }
    }
}
static void blur1(float *b, int w, int h, int ch, int r) {       // two box passes
    if (r<1) return; float k=1.f/(2*r+1);
    for (int pass=0;pass<2;pass++) {
        for (int y=0;y<h;y++) for (int c=0;c<ch;c++) { float s=0, *p=b+y*w*ch+c;
            for (int x=-r;x<=r;x++) s+=p[(x<0?0:x)*ch];
            for (int x=0;x<w;x++) { tmp[x]=s*k; s+=p[(x+r+1<w?x+r+1:w-1)*ch]-p[(x-r>0?x-r:0)*ch]; }
            for (int x=0;x<w;x++) p[x*ch]=tmp[x]; }
        int n=w*ch; static float sum[QW*3]; memset(sum,0,sizeof sum);
        for (int y=-r;y<=r;y++) for (int x=0;x<n;x++) sum[x]+=b[(y<0?0:y)*n+x];
        for (int y=0;y<h;y++) { const float *A=b+(y+r+1<h?y+r+1:h-1)*n, *B=b+(y-r>0?y-r:0)*n;
            for (int x=0;x<n;x++) { tmp[y*n+x]=sum[x]*k; sum[x]+=A[x]-B[x]; } }
        memcpy(b,tmp,sizeof(float)*n*h);
    }
}
static void addup(const float *q, float gain) {                   // bilinear 4x, additive
    for (int y=0;y<H;y++) { float fy=clamp((y+.5f)/4-.5f,0,QH-1.01f); int j=fy; fy-=j;
        for (int x=0;x<W;x++) { float fx=clamp((x+.5f)/4-.5f,0,QW-1.01f); int i=fx; fx-=i;
            const float *a=q+(j*QW+i)*3, *b=a+QW*3; float *o=img+(y*W+x)*3;
            for (int c=0;c<3;c++) o[c]+=gain*((a[c]*(1-fx)+a[c+3]*fx)*(1-fy)+(b[c]*(1-fx)+b[c+3]*fx)*fy); } } }

// ---- pictures prepared by prep.py ----------------------------
static unsigned char *load(const char *f, size_t n) {
    FILE *h=fopen(f,"rb"); unsigned char *p=malloc(n);
    if (!h||fread(p,1,n,h)!=n) { fprintf(stderr,"missing %s\n",f); exit(1); } fclose(h); return p; }
#define CAPH 220
static int ltr;                              // Latin captions are written left to right
static void caption(const unsigned char *m, int y0, float in, float out) {
    if (in<=0||out>=1) return;
    for (int y=0;y<CAPH;y++) for (int x=0;x<W;x++) {
        float a=m[y*W+x]/255.f; if (a<=0) continue;
        a*=ease(0,.16f,in*1.16f-(ltr?x:W-x)/(float)W)*(1-out);           // in reading order
        float *o=img+((y0+y)*W+x)*3; o[0]=lerp(o[0],1,a); o[1]=lerp(o[1],.88f,a); o[2]=lerp(o[2],.94f,a); } }
#define TAGW 300
#define TAGH 170
static void tag(const unsigned char *t, float show) {
    if (show<=0) return;
    V k=screen(v3(-.10f,TIE_Y-.05f,.95f)); float al=ease(0,.3f,show);
    float sw=.30f+.10f*sinf(T*1.7f)+1.1f*expf(-show*3.5f)*cosf(show*9), s=zoom/200*.72f;
    float hx=k.x-sinf(sw+.42f)*175*s*1.5f, hy=k.y+cosf(sw+.42f)*150*s*1.5f;
    for (int i=0;i<=400;i++) { float f=i/400.f, x=lerp(k.x,hx,f), y=lerp(k.y,hy,f)+sinf(f*PI)*9;
        for (int yy=y-1;yy<=y+2;yy++) for (int xx=x-1;xx<=x+2;xx++) {
            float d=clamp(1.5f-hypotf(xx-x,yy-y),0,1)*.35f*al; float *o=img+(yy*W+xx)*3;
            for (int c=0;c<3;c++) o[c]=lerp(o[c],.9f,d); } }
    float ang=-.22f+(sw-.3f)*.8f, c=cosf(ang), d=sinf(ang);
    for (int y=hy-260*s;y<hy+260*s&&y<STAGE;y++) for (int x=hx-340*s;x<hx+340*s;x++) {
        if (x<0||x>=W||y<0) continue; float X=(x-hx)/s, Y=(y-hy)/s;
        float u=X*c+Y*d+TAGW-32, v=-X*d+Y*c+TAGH/2.f; if (u<0||v<0||u>=TAGW-1||v>=TAGH-1) continue;
        int i=u,j=v; float fu=u-i,fv=v-j, px[4];
        for (int q=0;q<4;q++) { const unsigned char *p=t+(j*TAGW+i)*4+q;
            px[q]=((p[0]*(1-fu)+p[4]*fu)*(1-fv)+(p[TAGW*4]*(1-fu)+p[TAGW*4+4]*fu)*fv)/255; }
        float *o=img+(y*W+x)*3; for (int q=0;q<3;q++) o[q]=lerp(o[q],px[q],px[3]*al); } }

static int byz(const void *a, const void *b) { float x=((Glyph*)a)->z,y=((Glyph*)b)->z; return (x>y)-(x<y); }

int main(int argc, char **argv) {
    int from=atoi(argv[1]), to=atoi(argv[2]), step=argc>3?atoi(argv[3]):1, codeh=atoi(getenv("CODEH"));
    const char *lang=getenv("LANG_CODE"); ltr=lang&&strcmp(lang,"ar");
    size_t n=0; for (int i=0;i<9;i++) n+=26*MIP[i]*MIP[i];
    unsigned char *at=load("atlas.raw",n), *p=at;
    for (int i=0;i<9;i++) { int c=26*MIP[i]*MIP[i]; atlas[i]=malloc(c*4); for (int k=0;k<c;k++) atlas[i][k]=*p++/255.f; }
    unsigned char *c1=load("cap1.raw",W*CAPH), *c2=load("cap2.raw",W*CAPH), *tg=load("tag.raw",TAGW*TAGH*4);
    unsigned char *code=load("code.raw",(size_t)W*codeh*3), *out=malloc(W*H*3);
    light=norm(v3(-.35f,.80f,.62f));
    static const float R[ROSES][4]={{0,.26f,1.05f,1},{-.92f,.92f,.20f,.84f},{.95f,.88f,.24f,.86f},{-1.42f,.02f,.35f,.82f},
        {1.42f,-.04f,.32f,.82f},{-.74f,-.56f,.90f,.86f},{.78f,-.60f,.86f,.84f},{.05f,1.42f,-.30f,.86f},{.02f,-1.02f,.62f,.78f}};

    for (int f=from; f<to; f+=step) {
        T=f/(float)FPS; ng=0;
        // camera: close on one rose, then one long pull back
        float pull=ease(4.3f,8.8f,T);
        zoom=expf(lerp(logf(lerp(470,505,ease(0,4.8f,T))),logf(lerp(192,200,ease(8,16,T))),pull));
        float yaw=lerp(-.55f+.13f*T, .20f*sinf((T-8.f)*.55f), pull), pit=lerp(.30f+.10f*sinf(T*.5f),.12f,pull);
        cyaw=cosf(yaw); syaw=sinf(yaw); cpit=cosf(pit); spit=sinf(pit);
        target=mix(v3(0,.55f,1.15f),v3(0,-.72f,.2f),pull); camx=W/2; camy=lerp(620,664,pull);

        float pulse=1+.06f*sinf(T*1.6f), glow=lerp(.35f,1,ease(0,2.5f,T));
        for (int y=0;y<H;y++) for (int x=0;x<W;x++) { float *o=img+(y*W+x)*3;
            float dx=(x-W/2)/620.f, dy=(y-lerp(600,500,pull))/lerp(640,600,pull), g=expf(-(dx*dx+dy*dy)*1.7f)*glow*pulse*.62f;
            if (y>STAGE-140) g*=clamp((STAGE-y)/140.f,0,1);
            o[0]=.006f+AURA.x*g; o[1]=.002f+AURA.y*g; o[2]=.006f+AURA.z*g; }
        for (int i=0;i<STAGE*W;i++) zb[i]=-99;

        // drifting petals behind
        float pa=ease(1.8f,4.f,T); memset(qa,0,sizeof qa); memset(qb,0,sizeof qb);
        for (int i=0;i<30;i++) { float h=hash(i*17+3), sp=38+60*hash(i*17+4), sz;
            float y=fmodf(hash(i*17+5)*1700+T*sp*1.5f,1700)-120, x=hash(i*17+6)*1160-40+46*sinf(T*(.5f+h)+i);
            float r=h*6.28f+T*(h-.5f)*1.6f, ti=T*(.6f+h)+i, ro=T*(.4f+.7f*hash(i*17+7))+i*2;
            V tint=mix(CORE,OUTER,hash(i*17+8)); int k=i%5;
            if (k<3) { sz=16+20*h; petal(x,y,sz,r,ti,ro,mul(tint,.62f),pa,qa); }
            else if (k==3) { sz=52+34*h; petal(x<W/2?x*.35f:W-(W-x)*.35f,y*1.15f,sz,r,ti,ro,mul(tint,.50f),pa,qb); } }
        blur1(qa,QW,QH,3,1); addup(qa,1);

        // the first rose gathers from loose letters and opens
        float fly=clamp(.10f+T/2.9f,0,1);
        rose(v3(R[0][0],R[0][1],R[0][2]),v3(0,.86f,.62f),R[0][3],lerp(.05f,1,ease(1.7f,6.0f,T)),3,fly);
        for (int i=1;i<ROSES;i++) { float s=5.0f+.26f*i, g=outc(s,s+1.7f,T); if (g<.02f) continue;
            V p=v3(R[i][0],R[i][1],R[i][2]); p=mix(v3(p.x*.45f,p.y*.5f-.5f,p.z*.4f),p,g);
            rose(p,v3(R[i][0]*.42f,.86f,.55f+.1f*R[i][2]),R[i][3]*g,ease(s+.1f,s+3.0f,T),3+i*4,1); }
        for (int i=0;i<30;i++) { float a=lerp(-.70f,PI+.70f,(i+.8f*(hash(i+60)-.5f))/29.f), s=6.6f+.05f*i, q=hash(i+80);
            V d=v3(cosf(a)+1.1f*(hash(i+20)-.5f),sinf(a)*.8f+.1f+1.1f*(hash(i+30)-.5f),.9f*(hash(i+70)-.3f));
            leaf(v3(cosf(a)*(1.52f+.22f*q),sinf(a)*(1.30f+.28f*q)+.15f,-.95f+.45f*hash(i+90)),d,
                 .50f+.28f*hash(i+50),.20f+.07f*q,outc(s,s+1.2f,T),2000+i); }
        for (int i=0;i<7;i++) { float x=(i-3)*.42f, s=7.2f+.06f*i;
            leaf(v3(x*1.15f,-1.06f,.98f-.16f*fabsf(x)),v3(x*.7f+.3f*(hash(i)-.5f),-.45f,.8f),.60f,.21f,outc(s,s+1,T),2100+i); }
        paper(ease(7.0f,9.2f,T));
        for (int i=0;i<4;i++) band(loop,loops,i,i<2?.165f:.135f,ease(9.0f+.15f*i,10.3f+.15f*i,T));
        for (int i=0;i<2;i++) band(tail,tails,i,.115f,ease(9.7f,10.9f,T));
        knot(outc(9.0f,9.6f,T));

        // ambient occlusion from the depth buffer
        for (int y=0;y<STAGE/4;y++) for (int x=0;x<QW;x++) { float s=0; for (int j=0;j<4;j+=2) for (int i=0;i<4;i+=2) {
            float z=zb[(y*4+j)*W+x*4+i]; s+=z<-50?-1.6f:z; } zq[y*QW+x]=s/4; }
        for (int i=0;i<QW*(STAGE/4);i++) occ[i]=1;
        for (int k=0;k<2;k++) { memcpy(zs,zq,sizeof zs); int r=clamp(zoom*(k?.075f:.022f)/4,1,30); blur1(zs,QW,STAGE/4,1,r);
            for (int i=0;i<QW*(STAGE/4);i++) occ[i]*=1-clamp((zs[i]-zq[i])*(k?1.9f:5.0f),-.08f,k?.55f:.45f); }
        for (int y=0;y<STAGE;y++) for (int x=0;x<W;x++) if (zb[y*W+x]>-50) { float o=occ[(y/4)*QW+x/4]; o*=o;
            float *q=img+(y*W+x)*3; q[0]*=o; q[1]*=o<1?o*o:o; q[2]*=o; }

        qsort(gl,ng,sizeof *gl,byz);
        for (int i=0;i<ng;i++) { Glyph *g=gl+i; int x=clamp(g->x,0,W-1), y=clamp(g->y,0,STAGE-1);
            if (g->a<0) g->a=-g->a;                                    // still in flight: never hidden
            else { float d=zb[y*W+x]-g->z; g->a*=1-clamp((d-.022f)/.030f,0,1); if (g->a<.01f) continue;
                float o=occ[(y/4)*QW+x/4]; g->c=v3(g->c.x*o,g->c.y*(o<1?powf(o,1.6f):o),g->c.z*o); }
            g->c=mul(g->c,1.20f); stamp(g,STAGE); }

        tag(tg,T-10.6f);
        for (int i=0;i<30;i++) if (i%5==4) { float h=hash(i*17+3);  // sharp petals in front
            float y=fmodf(hash(i*17+5)*1700+T*(80+50*h),1700)-120, x=i%2?70+130*h:W-70-130*h;
            petal(x+30*sinf(T*.8f+i),y,26+12*h,h*6+T*.5f,T*.9f+i,T*.7f+i,mix(CORE,OUTER,h),pa,0); }
        for (int i=0;i<70;i++) { float h=hash(i+400), x=hash(i+500)*W+20*sinf(T*.4f+i), y=fmodf(hash(i+600)*STAGE-T*(8+18*h)+STAGE*2,STAGE);
            float a=(.25f+.35f*sinf(T*(1+h*2)+i))*pa; if (a<=0) continue; float r=1.2f+1.8f*h;
            for (int yy=y-5;yy<=y+5;yy++) for (int xx=x-5;xx<=x+5;xx++) if (xx>=0&&xx<W&&yy>=0&&yy<STAGE) {
                float d=((xx-x)*(xx-x)+(yy-y)*(yy-y))/(r*r), g=expf(-d)*a; float *o=img+(yy*W+xx)*3; o[0]+=g; o[1]+=g*.6f; o[2]+=g*.8f; } }

        caption(c1,1190,ease(1.6f,3.0f,T),ease(4.6f,5.4f,T));
        caption(c2,1244,ease(11.2f,12.6f,T),0);
        blur1(qb,QW,QH,3,4); addup(qb,.85f);

        // bloom
        for (int pass=0;pass<3;pass++) {
            if (!pass) for (int y=0;y<QH;y++) for (int x=0;x<QW;x++) for (int c=0;c<3;c++) { float s=0;
                for (int j=0;j<4;j++) for (int i=0;i<4;i++) s+=fmaxf(img[((y*4+j)*W+x*4+i)*3+c]-.34f,0); qa[(y*QW+x)*3+c]=fminf(s/16,.9f); }
            blur1(qa,QW,QH,3,pass==0?1:pass==1?6:20);
            if (!pass) memcpy(qb,qa,sizeof qb); else if (pass==1) for (int i=0;i<QW*QH*3;i++) qb[i]=qb[i]*.22f+qa[i]*.32f;
            else for (int i=0;i<QW*QH*3;i++) qb[i]+=qa[i]*.50f; }
        addup(qb,1);

        // source panel, scrolling with the film
        float sc=(codeh-(H-STAGE))*clamp(T/DURATION,0,1); int s0=sc; float sf=sc-s0;
        for (int y=STAGE;y<H;y++) { float e=clamp((y-STAGE-6)/70.f,0,1)*clamp((H-y)/90.f,0,1); int j=y-STAGE+s0; if (j>codeh-2) j=codeh-2;
            for (int x=0;x<W*3;x++) img[y*W*3+x]+=(code[j*W*3+x]*(1-sf)+code[(j+1)*W*3+x]*sf)/255*e*.80f; }
        for (int x=0;x<W;x++) { float e=sinf(PI*x/W); float *o=img+(STAGE*W+x)*3; o[0]+=.30f*e; o[1]+=.06f*e; o[2]+=.18f*e; }

        for (int i=0;i<W*H;i++) { float d=hash(i+f*7919)*1.6f-.8f; for (int c=0;c<3;c++) { float v=img[i*3+c];
            if (v>.72f) v=.72f+.28f*tanhf((v-.72f)/.40f); out[i*3+c]=clamp(v*255+d+.5f,0,255); } }
        fwrite(out,1,W*H*3,stdout);
        fprintf(stderr,"%d %d\n",f,ng);
    }
    return 0;
}

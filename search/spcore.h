// Core of the layered engine for an ARBITRARY set of boards (made by netfam_gpu). Boards of one class of filled cells mod 10, by number of gaps n = 0,1,2:
// an outline can hold only one n inside a class. P[n][prefix] = first outline with that prefix, L[n][s] = last LD heights. n=0: slot = s, nothing else stored (2 bytes per
// outline). n=1: o = first slot, K = set of gap cells, bit 4*column+depth-1 (depth 1..4 below the top). n=2: o, and E = sorted pair codes 40*cell1+cell2 (2 bytes per board).
#pragma once
#include "core.h"
#if !defined(__CUDACC_RTC__)
#include <math.h>
#endif
const int MW=10,MPL=162,MG=3,NCR=96,NSP=16;
struct W2{u64 l,h;};
struct Fam{int CO;int CLS;i8 co[162];int W,E,SP,G,CL,BM,SYM,NPL,PAR,SLIDE;Sh sh[19];u8 plp[MPL],pls[MPL],plx[MPL];int unit[6],pend[7];W2 all;};
struct Dat{const u32*P[3];const u16*L[3];const u32*o[3];const u64*K;const u16*E;const u8*X;u64 base[3],TOT;int nb,sa;u32 ns[3],np;int B,LD;};
struct Tg{u64 H,k;u32 s;u8 good,mir;}; // good: 0 not in the family, 1 not looked up yet, 2 = outline number s, k = its cells
struct PlE{Tg m,c;u8 ok,ng,m2,y;u8 gc[MG],gr[MG];}; // m: nothing clears; c: all rows below m2 clear
struct Gs{u8 n,c[2*MG],r[2*MG];};
HD int iabs(int a){return a<0?-a:a;}
HD int stp(const Fam&F,int a,int b){int d=iabs(a-b);return d<F.CL?d:F.CL;}
HD int st4(int d){return d<-4?0:d>4?8:d+4;}
HD int pco(const Fam&F,int i,int a,int b,int z){return F.co[((i==2||i==F.W-1)?0:81)+st4(b-a)*9+st4(z-b)];} // columns i-2, i-1, i
HD int rghc(const Fam&F,const i8*h){int s=0;if(F.CO){for(int i=2;i<F.W;i++)s+=pco(F,i,h[i-2],h[i-1],h[i]);}else for(int i=1;i<F.W;i++)s+=stp(F,h[i],h[i-1]);return s;}
HD long long C2(long long n){return n*(n-1)/2;} HD long long C3(long long n){return n*(n-1)*(n-2)/6;}
HD u64 hsh(u64 k){k*=0x9E3779B97F4A7C15ull;return k^(k>>31);}
HD u64 packh(const i8*h,int W){u64 k=0;for(int i=0;i<W;i++)k|=(u64)h[i]<<(4*i);return k;}
HD u64 rev4(u64 k,int W){u64 r=0;for(int i=0;i<W;i++)r|=(k>>(4*i)&15)<<(4*(W-1-i));return r;}
HD int popc64(u64 v){return popc((u32)v)+popc((u32)(v>>32));}
const u64 ONE5=0x0000210842108421ull,HI5=ONE5<<4;
HD u64 ge(u64 H,int t){return t>15?0:((H|HI5)-ONE5*t)&HI5;} // columns of height >= t (t>=1), one bit per field
HD u64 before(u64 m,int c,int mir){return mir?m>>(5*(c+1)):m&((1ull<<(5*c))-1);}
HD int lowb(u64 m){return (u32)m?31-clz32((u32)m&(0-(u32)m)):63-clz32((u32)(m>>32)&(0-(u32)(m>>32)));}
HD int hdig(int i){return i==0?1:i==1?0:i;} // column of digit i
HD u32 prefof(const Dat&Q,int n,u32 s,u32 lo,u32 hi){const u32*P=Q.P[n];while(lo<hi){u32 m=lo+(hi-lo+1)/2;if(P[m]<=s)lo=m;else hi=m-1;}return lo;}
HD void split(const Fam&F,const Dat&Q,const i8*h,u32&p,u32&l){p=l=0;for(int i=0;i<F.W;i++){int d=h[hdig(i)];if(i<F.W-Q.LD)p=p*Q.B+d;else l=l*Q.B+d;}}
HD void heights(const Fam&F,const Dat&Q,int n,u32 p,u32 s,i8*h){u32 l=Q.L[n][s];for(int i=F.W-1;i>=0;i--){if(i>=F.W-Q.LD){h[hdig(i)]=l%Q.B;l/=Q.B;}else{h[hdig(i)]=p%Q.B;p/=Q.B;}}}
HD u32 lookup(const Fam&F,const Dat&Q,const Tg&t,int n){if(!Q.ns[n])return ~0u;i8 h[MW];for(int i=0;i<F.W;i++){h[i]=(int)(t.H>>(5*(t.mir?F.W-1-i:i)))&31;if(h[i]>=Q.B)return ~0u;}u32 p,l;split(F,Q,h,p,l);const u16*L=Q.L[n];u32 a=Q.P[n][p],e=Q.P[n][p+1],b=e;while(a<b){u32 m=a+(b-a)/2;if(L[m]<l)a=m+1;else b=m;}return a<e&&L[a]==l?a:~0u;}
HD bool target(const Fam&F,const Dat&Q,const i8*h,Tg&t){t.good=0;int W=F.W,mx=h[0],mn=h[0];for(int i=1;i<W;i++){if(h[i]>mx)mx=h[i];if(h[i]<mn)mn=h[i];}if(mx-mn>F.SP||mn>F.G||mx>15)return false;if(rghc(F,h)>F.E)return false;t.mir=0;if(F.SYM){u64 k=packh(h,W);t.mir=rev4(k,W)<k;}t.H=0;for(int i=0;i<W;i++)t.H|=(u64)h[i]<<(5*i);t.good=1;return true;}
typedef long long i64;
// slot of the board with n gaps (rows lowered by sh), -1 if not in the family
HD i64 rankg(const Fam&F,const Dat&Q,Tg&t,const u8*gc,const u8*gr,int sh,int n){if(n>F.G||!t.good)return -1;if(t.good==1){u32 a=lookup(F,Q,t,n);if(a==~0u){t.good=0;return -1;}t.good=2;t.s=a;if(n==1)t.k=Q.K[a];}
 if(!n)return t.s;int b[2];for(int i=0;i<n;i++){int c=gc[i],e=((int)(t.H>>(5*c))&31)-1-(gr[i]-sh);if(e<1||e>4)return -1;b[i]=(t.mir?F.W-1-c:c)*4+e-1;}
 if(n==1)return t.k>>b[0]&1?(i64)(Q.base[1]+Q.o[1][t.s]+popc64(t.k&((1ull<<b[0])-1))):-1;
 int code=b[0]<b[1]?b[0]*40+b[1]:b[1]*40+b[0];u32 a=Q.o[2][t.s],e=Q.o[2][t.s+1],z=e;while(a<z){u32 m=a+(z-a)/2;if(Q.E[m]<code)a=m+1;else z=m;}return a<e&&Q.E[a]==code?(i64)(Q.base[2]+a):-1;}
HD u32 nboards(const Dat&Q,int n,u32 s){return n==0?1:Q.o[n][s+1]-Q.o[n][s];}
HD u64 first(const Dat&Q,int n,u32 s){return Q.base[n]+(n?Q.o[n][s]:s);}
HD void cell(const i8*h,int b,Gs&g){g.c[g.n]=b/4;g.r[g.n++]=h[b/4]-2-b%4;}
HD Gs unrank(const Dat&Q,int n,u32 s,u32 z,const i8*h){Gs g;g.n=0;if(n==1){u64 m=Q.K[s];while(z--)m&=m-1;cell(h,lowb(m),g);}else if(n==2){int c=Q.E[Q.o[2][s]+z];cell(h,c/40,g);cell(h,c%40,g);}return g;}
HD void prep(const Fam&F,const Dat&Q,const i8*h,int pl,PlE&e){const Sh&s=F.sh[F.pls[pl]];int x=F.plx[pl],y=0;e.ok=0;e.m.good=e.c.good=0;for(int i=0;i<s.w;i++){int d=h[x+i]-s.bot[i];if(d>y)y=d;}i8 g[MW];for(int i=0;i<F.W;i++)g[i]=h[i];int ng=0;bool many=false;for(int i=0;i<s.w;i++){for(int r=h[x+i];r<y+s.bot[i];r++){if(ng>=F.G){many=true;break;}e.gc[ng]=x+i;e.gr[ng++]=r;}int t=y+s.bot[i]+s.len[i];if(t>15)return;g[x+i]=t;}
 int m=99;for(int i=0;i<F.W;i++)if(g[i]<m)m=g[i];if(many){e.ng=0;e.m2=m;e.y=y;int lo=99;for(int i=0;i<s.w;i++)if(s.bot[i]<lo)lo=s.bot[i];if(m>y+lo)e.ok=2;return;}e.ok=1;e.ng=ng;e.m2=m;e.y=y;target(F,Q,g,e.m);if(m){for(int i=0;i<F.W;i++)g[i]-=m;target(F,Q,g,e.c);}}
HD u64 rdx(const Dat&Q,u64 i){if(!Q.nb)return Q.X[i>>3]>>(i&7)&1;u64 v=0;const u8*x=Q.X+i*Q.nb;for(int k=0;k<Q.nb;k++)v|=(u64)x[k]<<(8*k);return v;}
HD u64 swp(u64 v,int a){u64 m=(1ull<<a)-1;return ((v&m)<<a)|((v>>a)&m)|(v>>(2*a)<<(2*a));}
HD W2 fetch(const Dat&Q,const Tg&t,i64 r){W2 w;w.l=w.h=0;(t.mir?w.h:w.l)=rdx(Q,(u64)r);return w;} // l = straight, h = still mirrored
// general case: piece shape a at column x, row y on the real board
HD W2 place(const Fam&F,const Dat&Q,const i8*h,int a,int x,int y,const Gs&g){W2 z;z.l=z.h=0;const Sh&s=F.sh[a];u32 b[MW],f=0xffffffffu;for(int i=0;i<F.W;i++)b[i]=(1u<<h[i])-1;for(int j=0;j<g.n;j++)b[g.c[j]]&=~(1u<<g.r[j]);for(int i=0;i<s.w;i++)b[x+i]|=((1u<<s.len[i])-1)<<(y+s.bot[i]);for(int i=0;i<F.W;i++)f&=b[i];i8 k[MW];u8 c[MG],r[MG];int m=0;for(int i=0;i<F.W;i++){if(f){u32 v=b[i],q=f;while(q){int t=31-clz32(q);v=(v&((1u<<t)-1))|(v>>(t+1)<<t);q^=1u<<t;}b[i]=v;}k[i]=top(b[i]);}for(int i=0;i<F.W;i++){u32 u=((1u<<k[i])-1)&~b[i];while(u){if(m>=F.G)return z;c[m]=i;r[m++]=31-clz32(u&(0-u));u&=u-1;}}Tg t;if(!target(F,Q,k,t))return z;i64 q=rankg(F,Q,t,c,r,0,m);return q<0?z:fetch(Q,t,q);}
HD W2 child(const Fam&F,const Dat&Q,const i8*h,int pl,PlE&e,const Gs&g){W2 z;z.l=z.h=0;if(!e.ok)return z;if(e.ok==2)return place(F,Q,h,F.pls[pl],F.plx[pl],e.y,g);u8 c[2*MG],r[2*MG];int n=g.n;u32 rows=0;for(int j=0;j<n;j++){c[j]=g.c[j];r[j]=g.r[j];rows|=1u<<r[j];}for(int j=0;j<e.ng;j++){c[n]=e.gc[j];r[n]=e.gr[j];rows|=1u<<r[n++];}u32 lowm=(1u<<e.m2)-1,in=rows&lowm;
 if(in==lowm){i64 q=rankg(F,Q,e.m,c,r,0,n);return q<0?z:fetch(Q,e.m,q);}if(!in){i64 q=rankg(F,Q,e.c,c,r,e.m2,n);return q<0?z:fetch(Q,e.c,q);}return place(F,Q,h,F.pls[pl],F.plx[pl],e.y,g);}
// a gap that a neighbouring lower column leaves open to the side
HD bool sideopen(const Fam&F,const i8*h,const Gs&g){for(int j=0;j<g.n;j++){int c=g.c[j],r=g.r[j];if((c&&h[c-1]<=r)||(c+1<F.W&&h[c+1]<=r))return true;}return false;}
HD bool covers(const Dat&Q,const W2&U,u64 n){return !(n&~(U.l|(U.h?swp(U.h,Q.sa):0)));}
// resting places of shape a reached with sideways steps, below where a straight drop stops
HD void slides(const Fam&F,const Dat&Q,const i8*h,int a,const Gs&g,u64 need,W2&U){const Sh&s=F.sh[a];int nx=F.W-s.w+1,mt=0;const u32 AL=(1u<<20)-1;u32 b[MW],A1[MW],R[MW];for(int i=0;i<F.W;i++){b[i]=(1u<<h[i])-1;if(h[i]>mt)mt=h[i];}for(int j=0;j<g.n;j++)b[g.c[j]]&=~(1u<<g.r[j]);
 for(int x=0;x<nx;x++){u32 bad=0;for(int i=0;i<s.w;i++)for(int k=s.bot[i];k<s.bot[i]+s.len[i];k++)bad|=b[x+i]>>k;A1[x]=AL&~bad;R[x]=AL&~((1u<<mt)-1);}
 for(bool more=true;more;){more=false;for(int x=0;x<nx;x++){u32 r=R[x];if(x)r|=R[x-1]&A1[x];if(x+1<nx)r|=R[x+1]&A1[x];for(u32 z;(z=r|((r>>1)&A1[x]))!=r;)r=z;if(r!=R[x]){R[x]=r;more=true;}}}
 for(int x=0;x<nx;x++){int y0=0;for(int i=0;i<s.w;i++){int d=h[x+i]-s.bot[i];if(d>y0)y0=d;}u32 land=R[x]&~((A1[x]<<1)&AL)&((1u<<y0)-1);while(land){int y=31-clz32(land&(0-land));land&=land-1;W2 w=place(F,Q,h,a,x,y,g);U.l|=w.l;U.h|=w.h;if(covers(Q,U,need))return;}}}

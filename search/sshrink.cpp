// sphase.cpp plus KEEP=cost,spread,gaps,height: after RESUME keep only tidy bag-start boards, then iterate on; the answer is the greatest closed set with such bag starts
// Layer-by-layer engine: exact, one bag at a time, backwards. Layer j = boards with j pieces of the bag still to come, one bit per mask of j pieces.
// Layer j needs only layer j-1, and only ONE class of filled cells mod W, so the card holds two layers of one class; each layer may have its own family.
//   CPU g++ -O3 -march=native -std=c++17 -fopenmp phase.cpp -o phase_cpu       GPU nvcc -O3 -std=c++17 -arch=native -x cu phase.cpp -o phase_gpu -lpthread
// FAMS="t0 t1 .. tn" (family of layer j; t0 = tn = bag starts; one name = the same for all)  COST=.. ./phase W seconds [closed-set file]
// env BAG SLIDE CL THREADS NOALIVE=1 (forget the dead boards between bags) NOCACHE=1 STAT=s (tables stat.j for the bags s..s+4) QUIET INIT (class to end on)
#if defined(__CUDACC__)
#include <cuda_runtime.h>
#endif
#include "spcore.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>
#include <set>
#include <map>
#include <memory>
#include <algorithm>
#include <chrono>
#include <sstream>
#include <functional>
#include <thread>
#include <atomic>
#include <mutex>
using std::vector; using std::string;
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
#if defined(__CUDACC__)
static const bool GPU=true;
#else
static const bool GPU=false;
#endif
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
static u64 mix(u64 x){x^=x>>31;x*=0xA24BAED4963EE407ull;x^=x>>29;x*=0x9FB21C651E98DF25ull;return x^x>>32;}
static void mkfam(Fam&F,int G,const char*bag,int slide,int SP,int E){memset(&F,0,sizeof F);int W=F.W=10;F.G=G;F.SLIDE=slide;F.SP=SP;F.E=E;FILE*f=fopen(getenv("COST")?getenv("COST"):"","r");int e,a,bb,q,n0=0;if(!f){puts("COST: the cost file netfam_gpu was given");exit(2);}while(fscanf(f,"%d %d %d %d",&e,&a,&bb,&q)==4){F.co[e*81+(a+4)*9+bb+4]=q;n0++;}fclose(f);if(n0!=162){puts("COST: need 162 lines");exit(2);}F.CO=1;
  const char*nm="IOTSZJL";for(;*bag;bag++)F.BM|=1<<(strchr(nm,*bag)-nm);F.SYM=((F.BM>>3&1)==(F.BM>>4&1))&&((F.BM>>5&1)==(F.BM>>6&1));F.all.l=F.all.h=0;for(int m=0;m<128;m++)if(!(m&~F.BM))(m<64?F.all.l:F.all.h)|=1ull<<(m&63);
  typedef vector<std::pair<int,int>> V;vector<V> b={{{0,0},{1,0},{2,0},{3,0}},{{0,0},{1,0},{0,1},{1,1}},{{0,0},{1,0},{2,0},{1,1}},{{0,0},{1,0},{1,1},{2,1}},{{1,0},{2,0},{0,1},{1,1}},{{0,0},{1,0},{2,0},{0,1}},{{0,0},{1,0},{2,0},{2,1}}};
  int k=0,first[8];for(int p=0;p<7;p++){first[p]=k;std::set<V> s;V c=b[p];for(int r=0;r<4;r++){for(auto&q:c)q={-q.second,q.first};int mx=9,my=9;for(auto&q:c)mx=std::min(mx,q.first),my=std::min(my,q.second);for(auto&q:c)q.first-=mx,q.second-=my;std::sort(c.begin(),c.end());if(!s.insert(c).second)continue;Sh o;memset(&o,0,sizeof o);for(int i=0;i<4;i++)o.bot[i]=9;for(auto&q:c){o.w=std::max<int>(o.w,q.first+1);o.bot[q.first]=std::min<int>(o.bot[q.first],q.second);o.len[q.first]++;}F.sh[k++]=o;}}first[7]=k;
  static const int ord[7]={2,5,6,0,3,4,1},un[7]={0,1,2,3,3,4,4};int n=0;for(int i=0,u=-1;i<7;i++){while(u<un[i])F.unit[++u]=n;if(F.BM>>ord[i]&1)for(int a=first[ord[i]];a<first[ord[i]+1];a++)for(int x=0;x+F.sh[a].w<=W;x++){F.plp[n]=ord[i];F.pls[n]=a;F.plx[n++]=x;}F.pend[ord[i]]=n;}F.unit[5]=F.NPL=n;
}
// file: u64 magic,B,LD,np,SP,cost | 5 classes x 3 gap numbers x {outlines, boards} | per class and gap number: P (np+1 u32) L (u16) [o (outlines+1 u32)] [K u64 | E u16], each padded to 8 bytes
struct SetC{Dat Q;u64 TOT;Fam F;};
static SetC SC[10];static u64 hdr[6];
static void readset(const char*fn){int fd=open(fn,O_RDONLY);struct stat st;if(fd<0||fstat(fd,&st)){perror(fn);exit(2);}const u8*m=(const u8*)mmap(0,st.st_size,PROT_READ,MAP_SHARED,fd,0);if(m==MAP_FAILED){perror("mmap");exit(2);}memcpy(hdr,m,48);if(hdr[0]!=0x5e710){puts("SET: wrong file");exit(2);}const u64*c=(const u64*)(m+48);u64 at=48+240;auto get=[&](u64 b){const u8*p=m+at;at+=(b+7)/8*8;return p;};
 for(int k=0;k<5;k++){SetC&S=SC[2*k];memset(&S,0,sizeof S);Dat&Q=S.Q;Q.B=hdr[1];Q.LD=hdr[2];Q.np=hdr[3];u64 z=0;for(int n=0;n<3;n++){u64 s=c[(k*3+n)*2],b=c[(k*3+n)*2+1];if(s>=0xfffffff0ull||b>=0xffffffffull){puts("class too large");exit(3);}Q.ns[n]=s;Q.base[n]=z;z+=b;if(!s)continue;Q.P[n]=(const u32*)get((Q.np+1ull)*4);Q.L[n]=(const u16*)get(s*2);if(n)Q.o[n]=(const u32*)get((s+1)*4);if(n==1)Q.K=(const u64*)get(s*8);if(n==2)Q.E=(const u16*)get(b*2);}Q.TOT=S.TOT=z;}
 if(at!=(u64)st.st_size){puts("SET: wrong length");exit(2);}}
// masks of j pieces in the order [has S not Z][has Z not S][rest]; ex[p] = layer j-1 bits -> layer j bits, nd[p] = the way back, no[p] = masks without p
struct Tab{u64 ex[7][5][256],nd[7][5][256],no[7];u64 all;};
struct Cn{u64 alive,bits,evals;};
struct Ctx{Fam Fp,Fc;Dat Qp,Qc;const Tab*T;u8*out;int nbo;u32*al;int pb[7];u8 ord[7];}; // al = alive bits of the parents, nbo=0: the answer is only that bit
HD u64 tb(const u64 t[5][256],u64 v){return t[0][v&255]|t[1][v>>8&255]|t[2][v>>16&255]|t[3][v>>24&255]|t[4][v>>32&255];}
HD void clrbit(u32*a,u64 i){
#if defined(__CUDA_ARCH__)
 atomicAnd(a+(i>>5),~(1u<<(i&31)));
#else
 __atomic_fetch_and(a+(i>>5),~(1u<<(i&31)),__ATOMIC_RELAXED);
#endif
}
const int KB=8;
HD void dosurf(const Ctx&C,int gn,u32 s,Cn&cn){const Fam&F=C.Fp;const Dat&Q=C.Qp;u64 b0=first(Q,gn,s);u32 n=nboards(Q,gn,s);i8 h[MW];bool got=false;
 for(u32 a=0;a<n;){Gs g[KB];u64 N[KB];u32 z[KB];bool op[KB];int k=0;
  for(;a<n&&k<KB;a++){u64 i=b0+a;if(!(C.al[i>>5]>>(i&31)&1)){for(int q=0;q<C.nbo;q++)C.out[i*C.nbo+q]=0;continue;}if(!got){got=true;heights(F,Q,gn,prefof(Q,gn,s,0,Q.np-1),s,h);}z[k]=a;g[k]=unrank(Q,gn,s,a,h);op[k]=F.SLIDE&&sideopen(F,h,g[k]);N[k++]=C.T->all;}
  if(!k)break;cn.evals+=k;
  for(int o=0;o<7;o++){int p=C.ord[o];if(!(F.BM>>p&1))continue;W2 U[KB];u64 nd[KB];u32 todo=0;for(int j=0;j<k;j++){U[j].l=U[j].h=0;nd[j]=tb(C.T->nd[p],N[j]);if(nd[j])todo|=1u<<j;}int i0=C.pb[p],e0=F.pend[p];u32 used=todo;if(!todo)continue;
   for(int i=i0;i<e0&&todo;i++){PlE e;prep(C.Fc,C.Qc,h,i,e);if(!e.ok||!(e.m.good|(e.m2?1:0)))continue;for(int j=0;j<k;j++)if(todo>>j&1){W2 w=child(C.Fc,C.Qc,h,i,e,g[j]);if(w.l|w.h){U[j].l|=w.l;U[j].h|=w.h;if(covers(C.Qc,U[j],nd[j]))todo&=~(1u<<j);}}}
   for(int j=0;j<k;j++)if((todo>>j&1)&&op[j]){int l=-1;for(int i=i0;i<e0;i++)if(F.pls[i]!=l){l=F.pls[i];slides(C.Fc,C.Qc,h,l,g[j],nd[j],U[j]);if(covers(C.Qc,U[j],nd[j]))break;}}
   for(int j=0;j<k;j++)if(used>>j&1){u64 u=U[j].l|(U[j].h?swp(U[j].h,C.Qc.sa):0);N[j]&=tb(C.T->ex[p],u)|C.T->no[p];}}
  for(int j=0;j<k;j++){u64 i=b0+z[j];for(int q=0;q<C.nbo;q++)C.out[i*C.nbo+q]=(u8)(N[j]>>(8*q));if(N[j]){cn.alive++;cn.bits+=popc64(N[j]);}else clrbit(C.al,i);}}}
#if defined(__CUDACC__)
#define CK(x) do{cudaError_t e_=(x);if(e_!=cudaSuccess){fprintf(stderr,"CUDA error %s at line %d\n",cudaGetErrorString(e_),__LINE__);exit(3);}}while(0)
static u64 cur=0,peak=0;static std::map<void*,size_t> szs;
static void*dalloc(size_t b){void*p=0;if(!b)b=16;cudaError_t e=cudaMalloc(&p,b);if(e!=cudaSuccess){fprintf(stderr,"card out of memory asking for %.2f GB\n",b/1e9);exit(3);}szs[p]=b;cur+=b;peak=std::max(peak,cur);return p;}
static void dfree(void*p){if(p){cur-=szs[p];szs.erase(p);CK(cudaFree(p));}}
static void up(void*d,const void*h,size_t b){CK(cudaMemcpy(d,h,b,cudaMemcpyHostToDevice));}
static void down(void*h,const void*d,size_t b){CK(cudaMemcpy(h,d,b,cudaMemcpyDeviceToHost));}
__global__ void gatherk(const u64*sl,const u8*Y,const u32*al,int nbo,u8*out,u32 n){u32 i=blockIdx.x*blockDim.x+threadIdx.x;if(i>=n)return;u64 z=sl[i];int c=0;if(nbo)for(int q=0;q<nbo;q++)c+=__popc(Y[z*nbo+q]);else c=al[z>>5]>>(z&31)&1;out[i]=c;}
__global__ void surfk(const Ctx*D,int gn,u32 a,u32 n,Cn*tot){u32 i=blockIdx.x*blockDim.x+threadIdx.x;if(i>=n)return;Cn c={0,0,0};dosurf(*D,gn,a+i,c);if(c.evals){atomicAdd(&tot->alive,c.alive);atomicAdd(&tot->bits,c.bits);atomicAdd(&tot->evals,c.evals);}}
#else
static u64 cur=0,peak=0;static std::map<void*,size_t> szs;
static void*dalloc(size_t b){void*p=aligned_alloc(4096,(b+4096)/4096*4096);if(!p){fprintf(stderr,"out of memory asking for %.2f GB\n",b/1e9);exit(3);}szs[p]=b;cur+=b;peak=std::max(peak,cur);return p;}
static void dfree(void*p){if(p){cur-=szs[p];szs.erase(p);free(p);}}
static void up(void*d,const void*h,size_t b){memcpy(d,h,b);}
static void down(void*h,const void*d,size_t b){memcpy(h,d,b);}
#endif
// the index of one class on the card
struct Ix{Dat Q;vector<void*> own;~Ix(){for(void*p:own)dfree(p);}
 Ix(const Dat&d):Q(d){auto cp=[&](const void*h,size_t b){void*p=dalloc(b);up(p,h,b);own.push_back(p);return p;};for(int n=0;n<3;n++)if(d.ns[n]){Q.P[n]=(u32*)cp(d.P[n],(d.np+1ull)*4);Q.L[n]=(u16*)cp(d.L[n],d.ns[n]*2ull);if(n)Q.o[n]=(u32*)cp(d.o[n],(d.ns[n]+1ull)*4);if(n==1)Q.K=(u64*)cp(d.K,d.ns[1]*8ull);if(n==2)Q.E=(u16*)cp(d.E,d.o[2][d.ns[2]]*2ull);}}};
struct Smp{vector<u64> sl;vector<u32> s;vector<u8> n;vector<u32> cnt;}; // sampled boards of a class: slots, live masks summed over all layers of five bags
int main(int c,char**v){setvbuf(stdout,0,_IOLBF,0);int W=atoi(v[1]);double tm=atof(v[2]),t00=now();const char*bag=getenv("BAG")?getenv("BAG"):"IOTSZJL";int n=strlen(bag),BM=0;for(const char*b=bag;*b;b++)BM|=1<<(strchr("IOTSZJL",*b)-"IOTSZJL");
 if(!strchr("IOTSZJL",'I'))return 9;
 // masks
 vector<vector<int>> M(n+1);vector<int> sa(n+1,0),nb(n+1),pos(128,-1);for(int j=0;j<=n;j++){for(int k=0;k<3;k++)for(int m=0;m<128;m++)if(!(m&~BM)&&popc(m)==j){bool S=m>>3&1,Z=m>>4&1;int a=S&&!Z?0:Z&&!S?1:2;if(a==k){pos[m]=M[j].size();M[j].push_back(m);if(!k)sa[j]++;}}nb[j]=j?(M[j].size()+7)/8:0;}
 // the swap of S and Z must send mask number i of the first group to number i of the second one
 bool sz=(BM>>3&1)&&(BM>>4&1);if(!sz)std::fill(sa.begin(),sa.end(),0);else for(int j=1;j<=n;j++)for(int i=0;i<sa[j];i++)M[j][sa[j]+i]=0;
 if(sz)for(int j=1;j<=n;j++)for(int i=0;i<sa[j];i++){int m=M[j][i]^0x18;M[j][sa[j]+i]=m;pos[m]=sa[j]+i;}
 // J and L are swapped by the mirror too, so the full swap is a permutation of its own: order the masks as pairs {m, mirror(m)}
 auto mirm=[](int m){int r=m&7;if(m>>3&1)r|=16;if(m>>4&1)r|=8;if(m>>5&1)r|=64;if(m>>6&1)r|=32;return r;};
 for(int j=0;j<=n;j++){vector<int> A,B,R;for(int m=0;m<128;m++)if(!(m&~BM)&&popc(m)==j){int r=mirm(m);if(r&~BM||r==m)R.push_back(m);else if(m<r){A.push_back(m);B.push_back(r);}}M[j].clear();sa[j]=A.size();for(auto*x:{&A,&B,&R})for(int m:*x){pos[m]=M[j].size();M[j].push_back(m);}}
 vector<Tab> T(n+1);for(int j=1;j<=n;j++){Tab&t=T[j];memset(&t,0,sizeof t);t.all=(1ull<<M[j].size())-1;for(int p=0;p<7;p++)for(int m:M[j]){u64 b=1ull<<pos[m];if(!(m>>p&1)){t.no[p]|=b;continue;}int q=pos[m&~(1<<p)];u64 a=1ull<<q;for(int x=0;x<256;x++){if(x>>(q&7)&1)t.ex[p][q>>3][x]|=b;if(x>>(pos[m]&7)&1)t.nd[p][pos[m]>>3][x]|=a;}}}
 readset(getenv("SET"));{u64 t=0,g[3]={0,0,0},s=0;for(int k=0;k<10;k+=2){t+=SC[k].TOT;for(int n=0;n<3;n++){s+=SC[k].Q.ns[n];g[n]+=(n<2?SC[k].Q.base[n+1]:SC[k].TOT)-SC[k].Q.base[n];}}int G=g[2]?2:1;for(int k=0;k<10;k+=2)mkfam(SC[k].F,G,bag,getenv("SLIDE")?atoi(getenv("SLIDE")):0,hdr[4],hdr[5]);printf("set %s: %llu boards (gap-free %llu, one gap %llu, two gaps %llu), %llu outlines, spread<=%d, bag %s\n",getenv("SET"),t,g[0],g[1],g[2],s,(int)hdr[4],bag);}
 bool mem=!getenv("NOALIVE");auto fam=[&](int,int cl){return &SC[cl];};double tix=now()-t00;
 // SAMP=a,b,..: windows of five bags starting there, DMOD=one outline in that many (and every probe outline of netfam_gpu PROBE=m), files SAMPF.a SAMPF.b ..: 10 heights, gaps, 3 columns, 3 rows, live masks (0..128)
 vector<int> SW;if(getenv("SAMP")){std::stringstream ss(getenv("SAMP"));string x;while(std::getline(ss,x,','))SW.push_back(atoi(x.c_str()));}int samp=SW.empty()?0:SW[0];u64 PRB=getenv("PROBE")?atoll(getenv("PROBE")):0;u64 dmod=getenv("DMOD")?atoll(getenv("DMOD")):1000;vector<Smp> SM(10);if(samp){vector<std::thread> ts;for(int k=0;k<10;k+=2)ts.emplace_back([&,k]{const Dat&Q=SC[k].Q;Smp&S=SM[k];for(int n=0;n<3;n++){u32 pr=0;for(u32 s=0;s<Q.ns[n];s++){while(Q.P[n][pr+1]<=s)pr++;if((((u64)pr<<16|Q.L[n][s])*0xD6E8FEB86659FD93ull>>29)%dmod){if(!PRB)continue;i8 h[MW];heights(SC[k].F,Q,n,pr,s,h);u64 key=(u64)h[1]<<4|h[0];for(int i=2;i<10;i++)key=key<<4|h[i];if((key*0x9E3779B97F4A7C15ull>>33)%PRB)continue;}for(u32 a=0;a<nboards(Q,n,s);a++){S.sl.push_back(first(Q,n,s)+a);S.s.push_back(s);S.n.push_back(n);}}}S.cnt.assign(S.sl.size(),0);});for(auto&t:ts)t.join();}
 Tab*DT=(Tab*)dalloc(sizeof(Tab)*(n+1));up(DT,T.data(),sizeof(Tab)*(n+1));
 std::map<std::pair<int,int>,vector<u32>> AL; // alive bits per layer and class, on the host
 std::map<int,vector<u32>> KS;bool anyclosed=false;u64 worst=0;
 vector<bool> seen(W,false);for(int c0=getenv("INIT")?atoi(getenv("INIT")):0;c0<W;c0++){if(seen[c0]||(W%2==0&&c0%2))continue;int per=0;for(int e=c0;!seen[e];e=((e-4*n)%W+W)%W){seen[e]=true;per++;}
  // chain: K = boards of class e that survive `step` bags; step 0 = the whole family
  int e=c0;auto dk=fam(0,e);vector<u32> K((dk->TOT+31)/32,0xffffffffu);if(dk->TOT&31)K.back()=(1u<<(dk->TOT&31))-1;std::shared_ptr<Ix> ci;int same=0;if(!dk->TOT)continue;int s0=1;
  // CKPT=file: state after every CKN bags (default 5); RESUME=file goes on from there (same set, bag and SLIDE)
  auto io=[&](const char*fn,bool wr,int&st){string tmp=string(fn)+".tmp";FILE*f=fopen(wr?tmp.c_str():fn,wr?"wb":"rb");if(!f){perror(fn);exit(2);}bool ok=true;auto x=[&](void*p,size_t b){ok=ok&&(wr?fwrite(p,1,b,f):fread(p,1,b,f))==b;};u64 h[5]={0xc4e7,0,(u64)BM,(u64)atoi(getenv("SLIDE")?getenv("SLIDE"):"0"),0};for(int k=0;k<10;k+=2)h[1]=h[1]*1000003+SC[k].TOT;u64 g[5];memcpy(g,h,40);g[4]=st;x(g,40);if(!wr){if(!ok||memcmp(g,h,32)){puts("RESUME: other set or bag");exit(2);}st=g[4];}x(&e,4);x(&same,4);auto vec=[&](vector<u32>&v){u64 z=v.size();x(&z,8);if(!wr)v.resize(z);x(v.data(),z*4);};vec(K);int m=AL.size();x(&m,4);if(wr)for(auto&q:AL){int a[2]={q.first.first,q.first.second};x(a,8);vec(q.second);}else while(m--){int a[2];x(a,8);vec(AL[{a[0],a[1]}]);}m=KS.size();x(&m,4);if(wr)for(auto&q:KS){int a=q.first;x(&a,4);vec(q.second);}else while(m--){int a;x(&a,4);vec(KS[a]);}ok=!fclose(f)&&ok;if(!ok){puts("checkpoint: read or write failed");if(!wr)exit(2);}else if(wr)rename(tmp.c_str(),fn);};
  if(getenv("RESUME")){int st=0;io(getenv("RESUME"),false,st);s0=st+1;printf("resumed after bag %d\n",st);}if(getenv("KEEP")){int A=0,Bq=0,Gq=0,Mq=99;sscanf(getenv("KEEP"),"%d,%d,%d,%d",&A,&Bq,&Gq,&Mq);u64 kept=0,was=0;auto fil=[&](int cl,vector<u32>&v,bool tell){const Dat&Q=SC[cl].Q;for(int n1=0;n1<3;n1++){if(!Q.ns[n1])continue;u32 np1=Q.np;vector<std::thread> tt;std::atomic<u32> nx{0};std::mutex mu;for(int t=0;t<10;t++)tt.emplace_back([&]{u64 k1=0,w1=0;for(;;){u32 lo=nx.fetch_add(65536);if(lo>=np1)break;u32 hi=std::min(np1,lo+65536);for(u32 pr=lo;pr<hi;pr++)for(u32 s=Q.P[n1][pr];s<Q.P[n1][pr+1];s++){i8 h[MW];heights(SC[cl].F,Q,n1,pr,s,h);int mn=99,mx=0,c0=rghc(SC[cl].F,h);for(int i=0;i<10;i++){mn=std::min<int>(mn,h[i]);mx=std::max<int>(mx,h[i]);}bool ok=c0<=A&&mx-mn<=Bq&&n1<=Gq&&mx<=Mq;u64 f0=first(Q,n1,s);for(u32 a1=0;a1<nboards(Q,n1,s);a1++){u64 i=f0+a1;if(__atomic_load_n(&v[i>>5],__ATOMIC_RELAXED)>>(i&31)&1){w1++;if(ok)k1++;else __atomic_fetch_and(&v[i>>5],~(1u<<(i&31)),__ATOMIC_RELAXED);}}}}std::lock_guard<std::mutex> g(mu);if(tell){kept+=k1;was+=w1;}});for(auto&t:tt)t.join();}};
   for(auto&q:KS)fil(q.first,q.second,true);for(auto&q:AL)if(q.first.first==n)fil(q.first.second,q.second,false);K=KS[e];KS.clear();same=0;printf("KEEP %s: %llu of %llu bag-start boards\n",getenv("KEEP"),kept,was);if(getenv("COUNT"))exit(0);}int ckn=getenv("CKN")?atoi(getenv("CKN")):5;
  for(int step=s0;;step++){if(getenv("DUMP")){anyclosed=true;puts("DUMP of a checkpoint, not a closed set");break;}u8*X=0;double ts=now(),kt=0;string line;u64 full=0,ev=0;u64 smax=0;
   auto dc=fam(0,e);ci=std::make_shared<Ix>(dc->Q);{X=(u8*)dalloc(K.size()*4+8);up(X,K.data(),K.size()*4);}
   for(int j=1;j<=n;j++){int cl=((e-4*j)%W+W)%W;auto dp=fam(j,cl);auto pi=std::make_shared<Ix>(dp->Q);u64 TOT=dp->TOT;auto&al=AL[{j,cl}];if(al.empty()||!mem){al.assign((TOT+31)/32+1,0xffffffffu);al[TOT>>5]=(1u<<(TOT&31))-1;if((TOT>>5)+1<al.size())al.back()=0;}
    u32*dal=(u32*)dalloc(al.size()*4);up(dal,al.data(),al.size()*4);int nbo=j==n?0:nb[j];u8*Y=nbo?(u8*)dalloc(TOT*nbo+8):0;
    Ctx C;C.Fp=dp->F;C.Fc=dp->F;C.Qp=pi->Q;C.Qc=ci->Q;C.Qc.X=X;C.Qc.nb=j==1?0:nb[j-1];C.Qc.sa=sa[j-1];C.T=DT+j;C.out=Y;C.nbo=nbo;C.al=dal;static const u8 o7[7]={3,4,1,2,5,6,0};static const int ordp[7]={2,5,6,0,3,4,1};{int b=0;for(int i=0;i<7;i++){int p=ordp[i];C.pb[p]=b;if(BM>>p&1)b=C.Fp.pend[p];}for(int i=0;i<7;i++)C.ord[i]=o7[i];}
    smax=std::max(smax,cur);double tk=now();Cn tot={0,0,0};
#if defined(__CUDACC__)
    Cn*dt=(Cn*)dalloc(sizeof(Cn));CK(cudaMemset(dt,0,sizeof(Cn)));Ctx*DC=(Ctx*)dalloc(sizeof(Ctx));up(DC,&C,sizeof C);const u32 CHU=1u<<25;for(int gn=0;gn<3;gn++)for(u32 ns=dp->Q.ns[gn],a=0;a<ns;a+=std::min(CHU,ns-a)){u32 m=std::min(CHU,ns-a);surfk<<<(m+255)/256,256>>>(DC,gn,a,m,dt);CK(cudaGetLastError());CK(cudaDeviceSynchronize());if(now()-t00>tm)break;}down(&tot,dt,sizeof tot);dfree(dt);dfree(DC);
#else
    u64 x0=0,x1=0,x2=0;
    for(int gn=0;gn<3;gn++)
    #pragma omp parallel for schedule(dynamic,512) reduction(+:x0,x1,x2)
    for(u32 s=0;s<dp->Q.ns[gn];s++){if(now()-t00>tm)continue;Cn q={0,0,0};dosurf(C,gn,s,q);x0+=q.alive;x1+=q.bits;x2+=q.evals;}
    tot.alive=x0;tot.bits=x1;tot.evals=x2;
#endif
    if(now()-t00>tm){printf("TIME UP in bag %d layer %d (peak %.3f GB)\n",step,j,peak/1e9);exit(0);}
    kt+=now()-tk;down(al.data(),dal,al.size()*4);
    if(samp&&step>=samp&&step<samp+5){Smp&S=SM[cl];u32 m=S.sl.size();vector<u8> o(m);
#if defined(__CUDACC__)
     if(m){u64*q=(u64*)dalloc(m*8ull);u8*r=(u8*)dalloc(m);up(q,S.sl.data(),m*8ull);gatherk<<<(m+255)/256,256>>>(q,Y,dal,nbo,r,m);CK(cudaGetLastError());down(o.data(),r,m);dfree(q);dfree(r);}
#else
     for(u32 i=0;i<m;i++){u64 z=S.sl[i];int c=0;if(nbo)for(int q=0;q<nbo;q++)c+=popc(Y[z*nbo+q]);else c=dal[z>>5]>>(z&31)&1;o[i]=c;}
#endif
     for(u32 i=0;i<m;i++)S.cnt[i]+=o[i];
     if(j==n&&step==samp+4){string fn=string(getenv("SAMPF")?getenv("SAMPF"):"samp")+"."+std::to_string(samp);FILE*f=fopen(fn.c_str(),"wb");u64 tot=0;for(int k=0;k<10;k+=2){const Dat&Q=SC[k].Q;Smp&T1=SM[k];for(size_t i=0;i<T1.sl.size();i++){int n1=T1.n[i];u32 s=T1.s[i];i8 h[MW];heights(SC[k].F,Q,n1,prefof(Q,n1,s,0,Q.np-1),s,h);Gs g=unrank(Q,n1,s,(u32)(T1.sl[i]-first(Q,n1,s)),h);u8 r[18]={0};for(int q=0;q<10;q++)r[q]=h[q];r[10]=n1;for(int q=0;q<n1;q++){r[11+q]=g.c[q];r[14+q]=g.r[q];}r[17]=T1.cnt[i];fwrite(r,1,18,f);tot++;}}fclose(f);printf("%llu sampled boards written\n",tot);for(auto&T1:SM)std::fill(T1.cnt.begin(),T1.cnt.end(),0);SW.erase(SW.begin());samp=SW.empty()?0:SW[0];if(getenv("SAMPSTOP")&&!samp)exit(0);}}
    dfree(dal);ev+=tot.evals;char bf[80];snprintf(bf,80," %d:%llu/%llu/%.4f",j,tot.alive,TOT,(double)tot.bits/TOT/M[j].size());line+=bf;
    dfree(X);X=Y;ci=pi;if(j==n){full=tot.alive;K.assign(al.begin(),al.begin()+(TOT+31)/32);}}
   e=((e-4*n)%W+W)%W;auto it=KS.find(e);bool eq=it!=KS.end()&&it->second==K;KS[e]=K;same=eq?same+1:0;
   printf("bag %d class %d: full-bag boards %llu | layers alive/size/share%s | %.1fs, %.3g boards/s, card %.3f GB\n",step,e,full,line.c_str(),now()-ts,ev/kt,smax/1e9);
   if(e==0)printf("   empty board alive: %d\n",(int)(K[0]&1));if(!full){printf("EMPTY after %d bags (classes in this loop: %d)\n",step,per);for(int q=0,x=e;q<per;q++,x=((x-4*n)%W+W)%W)KS.erase(x);break;}if(getenv("CKPT")&&full&&step%ckn==0){int st=step;io(getenv("CKPT"),true,st);}if(same>=per){printf("CLOSED after %d bags\n",step);anyclosed=true;break;}}
  if(getenv("INIT"))break;}
 // list and digest of the closed set (same digest as dense10)
 u64 dig=0,cnt=0;FILE*f=c>3&&anyclosed?fopen(v[3],"w"):0;for(auto&q:KS){auto S=fam(0,q.first);const Dat&Q=S->Q;const Fam&F=S->F;for(int n1=0;n1<3;n1++){u32 pr=0;for(u32 s=0;s<Q.ns[n1];s++){while(Q.P[n1][pr+1]<=s)pr++;u64 i0=first(Q,n1,s);for(u32 a=0;a<nboards(Q,n1,s);a++){u64 i=i0+a;if(!(q.second[i>>5]>>(i&31)&1))continue;i8 h[MW];heights(F,Q,n1,pr,s,h);Gs g=unrank(Q,n1,s,a,h);u32 b[MW];for(int j=0;j<W;j++)b[j]=(1u<<h[j])-1;for(int j=0;j<g.n;j++)b[g.c[j]]&=~(1u<<g.r[j]);u64 x=7;for(int j=0;j<W;j++){x=mix(x*31+b[j]);if(f)fprintf(f,j?" %u":"%u",b[j]);}if(f)fputc('\n',f);dig+=x;cnt++;}}}}if(f)fclose(f);
 printf("total %llu full-bag boards, digest %016llx, peak memory %.3f GB, index building %.0fs, all %.0fs\n",cnt,dig,peak/1e9,tix,now()-t00);}

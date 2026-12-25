// netfam_gpu OUT SPREAD MAXCOST THREADS : a set of boards (width 10, gap-free or one gap at most 4 below its column top) in the file format of sphase.
//   COST=pair costs (loose filter; sphase must get the same file).  NET=weights LIN=additive bound TARGET=millions [MARGIN=1]: the boards with the best net score.
//   FAM=table: the boards of a kind table (control).   SAMPLE=k (with NET): one outline in k with its best score, to fit LIN (fitlin.py)
//   PROBE=m PSP=13 PCM=44: also every board of one outline in m up to that spread and cost (chosen by a hash of its heights), so that sphase PROBE=m can measure boards the net would not take
//   GPU nvcc -O3 -std=c++17 -arch=native -Xcompiler -march=native,-ffast-math -x cu netfam_gpu.cpp -o netfam_gpu -lpthread      CPU g++ -O3 -march=native -ffast-math -std=c++17 netfam_gpu.cpp -o netfam_c -lpthread
#if defined(__CUDACC__)
#include <cuda_runtime.h>
#define HD __host__ __device__ inline
#else
#define HD inline
#endif
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <string>
#include <algorithm>
#include <functional>
#include <random>
#include <fstream>
#include <thread>
#include <atomic>
#include <mutex>
#include <chrono>
#include <fcntl.h>
#include <unistd.h>
using std::vector;using std::min;using std::max; typedef unsigned long long u64; typedef uint32_t u32; typedef uint16_t u16;
#ifndef N1
#define N1 64
#endif
#ifndef N2
#define N2 32
#endif
const int I0=420,NB=4000; // inputs: 9 steps x 17, 10 heights over the lowest x 12, 2 x 10 columns x 7 depths, 4 gap numbers, 3 lowest columns
struct Net{float w1[I0][N1],w2[N1][N2],w3[N2],b1[N1],b2[N2],b3;}; static Net nt;
HD int cl8(int d){return (d<-8?-8:d>8?8:d)+8;}
HD void ungap(u64 o,int*h){h[1]=o>>36&15;h[0]=o>>32&15;for(int i=2;i<10;i++)h[i]=o>>(4*(9-i))&15;}
HD float tail(const Net&n,const float*a,const float*x){float y[N2];for(int j=0;j<N2;j++)y[j]=n.b2[j];for(int i=0;i<N1;i++){float v=a[i]+x[i];if(v>0)for(int j=0;j<N2;j++)y[j]+=v*n.w2[i][j];}float r=n.b3;for(int j=0;j<N2;j++)if(y[j]>0)r+=y[j]*n.w3[j];return r;}
template<class F> HD void score(const Net&n,u64 o,F f){int h[10];ungap(o,h);int lo=99,s=0;for(int i=0;i<10;i++){if(h[i]<lo)lo=h[i];s+=h[i];}float a[N1];int g=s&1;for(int k=0;k<N1;k++)a[k]=n.b1[k]+n.w1[413+g][k]+n.w1[417+lo][k];for(int i=0;i<10;i++){int z=h[i]-lo;const float*p=n.w1[153+12*i+(z<11?z:11)];for(int k=0;k<N1;k++)a[k]+=p[k];if(i){p=n.w1[17*(i-1)+cl8(h[i]-h[i-1])];for(int k=0;k<N1;k++)a[k]+=p[k];}}
 if(!g){if(!lo)f(63,tail(n,a,n.w1[419]));return;}for(int c=0;c<10;c++)for(int e=1;e<=4;e++){int r=h[c]-1-e;if(r<0||(lo==1&&r))continue;f(4*c+e-1,tail(n,a,n.w1[273+7*c+e]));}}
HD int bin(float x){int q=(int)((x+12)*250);return q<0?0:q>=NB?NB-1:q;}
static int co[162],SM,CM,TB[3][96][16][4];static float LT=-1e9,lp[2][17][17],lu[5][12],lc[2][2],bst[2][11][17][16];static bool net,lin;
inline int s4(int d){return d<-4?0:d>4?8:d+4;}
inline float lad(int lo,int i,int d1,int h1,int z){return lp[(i==2||i==9)?0:1][d1][cl8(z-h1)]+lu[min(i,9-i)][min(z-lo,11)];}
static int cstb[11][9][16]; // least cost still to come
static void mkb(){for(int lo=0;lo<2;lo++)for(int i=10;i>=2;i--)for(int d=0;d<17;d++)for(int h=0;h<16;h++){float b=i==10?0:-1e9;if(i<10)for(int z=lo;z<=min(15,lo+SM);z++)b=max(b,lad(lo,i,d,h,z)+bst[lo][i+1][cl8(z-h)][z]);bst[lo][i][d][h]=b;}}
// outlines of one partition (h1,h0,h2) in key order
static u64 PRB=0;static int PSP=0,PCM=0;inline bool probe(u64 key){return PRB&&(key*0x9E3779B97F4A7C15ull>>33)%PRB==0;}
struct Walk{bool pw=false;int SM=::SM,CM=::CM;bool lin=::lin;int h[10],lo,sub;std::mt19937_64 R;vector<u64>*out;float cm;
 void go(int i,int s,bool low,float q,u64 key){if(i==6&&sub>1&&R()%sub)return;if(i==10){if(!low||(pw&&!probe(key)))return;u64 k=0,r=0;int sum=0;for(int j=0;j<10;j++){k|=(u64)h[j]<<(4*j);r|=(u64)h[j]<<(4*(9-j));sum+=h[j];}if(r<k||(!(sum&1)&&lo)||(lin&&q-cm+lc[lo][sum&1]<LT))return;out->push_back(key);return;}
  int d=cl8(h[i-1]-h[i-2]),d4=s4(h[i-1]-h[i-2])*9+((i==2||i==9)?0:81);for(int z=lo;z<=min(15,lo+SM);z++){if(i==9&&!low&&z!=lo)break;int t=s+co[d4+s4(z-h[i-1])];if(t>CM)continue;float q2=q;if(lin){q2+=lad(lo,i,d,h[i-1],z);if(q2+bst[lo][i+1][cl8(z-h[i-1])][z]<LT)continue;}h[i]=z;go(i+1,t,low||z==lo,q2,key<<4|z);}}
 void part(int a,int sb,u64 seed,vector<u64>&o){sub=sb;R.seed(seed*100000+a);vector<u64> v[2];int x1=a>>8&15,x0=a>>4&15,x2=a&15;for(lo=0;lo<2;lo++){if(min(x1,min(x0,x2))<lo||max(x1,max(x0,x2))>lo+SM)continue;out=&v[lo];h[0]=x0;h[1]=x1;h[2]=x2;int s=co[s4(x1-x0)*9+s4(x2-x1)];if(s>CM)continue;cm=max(lc[lo][0],lc[lo][1]);float q=lin?cm+lu[0][min(x0-lo,11)]+lu[1][min(x1-lo,11)]+lad(lo,2,cl8(x1-x0),x1,x2):0;go(3,s,x0==lo||x1==lo||x2==lo,q,a);}
  o.resize(v[0].size()+v[1].size());std::merge(v[0].begin(),v[0].end(),v[1].begin(),v[1].end(),o.begin());}};
#if defined(__CUDACC__)
#define CK(x) do{cudaError_t e_=(x);if(e_!=cudaSuccess){fprintf(stderr,"CUDA error %s at line %d\n",cudaGetErrorString(e_),__LINE__);exit(3);}}while(0)
__global__ void maskk(const Net*n,const u64*in,u64*out,float cut,u32 m){u32 i=blockIdx.x*blockDim.x+threadIdx.x;if(i>=m)return;u64 r=0;score(*n,in[i],[&](int b,float x){if(x>=cut)r|=1ull<<b;});out[i]=r;}
__global__ void histk(const Net*n,const u64*in,u32*hs,u32 m){u32 i=blockIdx.x*blockDim.x+threadIdx.x;if(i>=m)return;score(*n,in[i],[&](int b,float x){atomicAdd(hs+bin(x)+(b==63?0:NB),1u);});}
const int NL=4;const u32 BAT=1u<<22;struct Lane{std::mutex m;u64*in,*out;u32*hs;cudaStream_t st;};static Lane LN[NL];static Net*dn;static std::atomic<u32> turn{0};
static void ginit(){CK(cudaMalloc(&dn,sizeof(Net)));CK(cudaMemcpy(dn,&nt,sizeof(Net),cudaMemcpyHostToDevice));for(auto&l:LN){CK(cudaMalloc(&l.in,BAT*8ull));CK(cudaMalloc(&l.out,BAT*8ull));CK(cudaMalloc(&l.hs,2*NB*4));CK(cudaStreamCreate(&l.st));}}
static void masks(const u64*in,u64 n,u64*out,float cut){for(u64 a=0;a<n;a+=BAT){u32 m=min<u64>(BAT,n-a);Lane&l=LN[turn++%NL];std::lock_guard<std::mutex> g(l.m);CK(cudaMemcpyAsync(l.in,in+a,m*8ull,cudaMemcpyHostToDevice,l.st));maskk<<<(m+255)/256,256,0,l.st>>>(dn,l.in,l.out,cut,m);CK(cudaMemcpyAsync(out+a,l.out,m*8ull,cudaMemcpyDeviceToHost,l.st));CK(cudaStreamSynchronize(l.st));}}
static void hist(const u64*in,u64 n,vector<double>&H){for(u64 a=0;a<n;a+=BAT){u32 m=min<u64>(BAT,n-a);Lane&l=LN[turn++%NL];std::lock_guard<std::mutex> g(l.m);vector<u32> h(2*NB);CK(cudaMemsetAsync(l.hs,0,2*NB*4,l.st));CK(cudaMemcpyAsync(l.in,in+a,m*8ull,cudaMemcpyHostToDevice,l.st));histk<<<(m+255)/256,256,0,l.st>>>(dn,l.in,l.hs,m);CK(cudaMemcpyAsync(h.data(),l.hs,2*NB*4,cudaMemcpyDeviceToHost,l.st));CK(cudaStreamSynchronize(l.st));for(int i=0;i<2*NB;i++)H[i]+=h[i];}}
#else
static void ginit(){}
static void masks(const u64*in,u64 n,u64*out,float cut){for(u64 i=0;i<n;i++){u64 r=0;score(nt,in[i],[&](int b,float x){if(x>=cut)r|=1ull<<b;});out[i]=r;}}
static void hist(const u64*in,u64 n,vector<double>&H){for(u64 i=0;i<n;i++)score(nt,in[i],[&](int b,float x){H[bin(x)+(b==63?0:NB)]++;});}
#endif
static void tmask(const u64*in,u64 n,u64*out){for(u64 i=0;i<n;i++){int h[10];ungap(in[i],h);int lo=99,mx=0,s=0,c=0;for(int j=0;j<10;j++)lo=min(lo,h[j]),mx=max(mx,h[j]),s+=h[j];for(int j=2;j<10;j++)c+=co[((j==2||j==9)?0:81)+s4(h[j-1]-h[j-2])*9+s4(h[j]-h[j-1])];const int*t=TB[lo][c][mx-lo];u64 m=0;if(!(s&1)){if(!lo&&t[0]>=0)m=1ull<<63;}else for(int j=0;j<10;j++)for(int e=1;e<=min(4,t[1]);e++){int r=h[j]-1-e;if(r>=0&&!(lo&&r))m|=1ull<<(4*j+e-1);}out[i]=m;}}
int main(int c,char**v){setvbuf(stdout,0,_IOLBF,0);if(c<5)return 2;SM=atoi(v[2]);CM=atoi(v[3]);int th=atoi(v[4]);{std::ifstream f(getenv("COST"));int e,a,b,z;while(f>>e>>a>>b>>z)co[e*81+(a+4)*9+b+4]=z;}net=getenv("NET");auto T0=std::chrono::steady_clock::now();auto el=[&]{return std::chrono::duration<double>(std::chrono::steady_clock::now()-T0).count();};if(SM>14){puts("spread at most 14");return 2;}
 if(net){FILE*f=fopen(getenv("NET"),"rb");if(!f||fread(&nt,sizeof nt,1,f)!=1||fgetc(f)!=EOF){puts("NET: wrong size");return 2;}fclose(f);for(int k=0;k<N1;k++)nt.w1[419][k]=0;ginit();}
 else{memset(TB,-1,sizeof TB);std::ifstream f(getenv("FAM"));int m,r,s,g,d;while(f>>m>>r>>s>>g>>d)if(r<96&&s<16)TB[m][r][s][g]=d;}
 if(getenv("LIN")){std::ifstream f(getenv("LIN"));for(auto&a:lp)for(auto&b:a)for(float&x:b)f>>x;for(auto&a:lu)for(float&x:a)f>>x;for(auto&a:lc)for(float&x:a)f>>x;if(!f){puts("LIN: wrong size");return 2;}lin=true;mkb();}
 if(getenv("PROBE")){PRB=atoll(getenv("PROBE"));PSP=max(SM,atoi(getenv("PSP")));PCM=max(CM,atoi(getenv("PCM")));if(PSP>14)return 2;}int B=min(15,max(SM,PSP)+1)+1;vector<int> pt;for(int a=0;a<4096;a++)if((a>>8)<B&&(a>>4&15)<B&&(a&15)<B)pt.push_back(a);
 auto par=[&](auto fn){std::atomic<size_t> nx{0};vector<std::thread> ts;for(int t=0;t<th;t++)ts.emplace_back([&,t]{for(;;){size_t a=nx++;if(a>=pt.size())return;fn(a,t);}});for(auto&t:ts)t.join();};
 if(getenv("SAMPLE")){int sb=atoi(getenv("SAMPLE"));vector<vector<float>> O(pt.size());par([&](size_t a,int){Walk w;vector<u64> o;w.part(pt[a],sb,5,o);for(u64 k:o){float b=-99;score(nt,k,[&](int,float x){b=max(b,x);});if(b<-90)continue;int h[10];ungap(k,h);for(int j=0;j<10;j++)O[a].push_back(h[j]);O[a].push_back(b);}});FILE*f=fopen(v[1],"wb");for(auto&o:O)fwrite(o.data(),4,o.size(),f);fclose(f);return 0;}
 float cut=0,mar=getenv("MARGIN")?atof(getenv("MARGIN")):1;
 if(net){double tm=atof(getenv("TARGET"))*1e6;int sub=getenv("SUB")?atoi(getenv("SUB")):(int)max(1.,tm/2e6);LT=-3.5;for(int it=0;it<6;it++){vector<vector<double>> H(th,vector<double>(2*NB,0));std::atomic<u64> no{0};par([&](size_t a,int t){Walk w;vector<u64> o;w.part(pt[a],sub,1,o);no+=o.size();hist(o.data(),o.size(),H[t]);});for(int t=1;t<th;t++)for(int i=0;i<2*NB;i++)H[0][i]+=H[t][i];double z=0,g=0;int i=NB-1;for(;i>0&&z*sub<tm;i--){z+=H[0][i]+H[0][i+NB];g+=H[0][i+NB];}cut=(i+1)/250.f-12;
   printf("bound %.2f: %.0fM outlines pass; cut %.3f for %.0fM boards, %.0fM with a gap, %.1fs\n",LT,no.load()*(double)sub/1e6,cut,z*sub/1e6,g*sub/1e6,el());float want=cut-mar;if(!lin||fabsf(want-LT)<.1||(it>1&&LT<=want&&want-LT<.3)){break;}LT=want;}if(lin&&cut-LT<mar-.35){printf("bound too tight (cut-bound %.2f)\n",cut-LT);return 3;}}
 int LD=pow(B,7)>3e8?4:3;if(getenv("LD"))LD=atoi(getenv("LD"));u32 np=1;for(int i=0;i<10-LD;i++)np*=B;
 struct Out{vector<u32> p[10];vector<u16> l[10];vector<u64> k;vector<u32> kc;vector<u64> K[5];};vector<Out> O(pt.size());std::atomic<u64> pass{0},npb{0};
 par([&](size_t a,int){Walk w;vector<u64> o,m;w.part(pt[a],1,1,o);pass+=o.size();m.resize(o.size());if(net)masks(o.data(),o.size(),m.data(),cut);else tmask(o.data(),o.size(),m.data());if(PRB){Walk w2;w2.pw=true;w2.SM=PSP;w2.CM=PCM;w2.lin=false;vector<u64> q,oo,mm;w2.part(pt[a],1,1,q);size_t i=0;for(u64 k:q){while(i<o.size()&&o[i]<k){oo.push_back(o[i]);mm.push_back(m[i++]);}if(i<o.size()&&o[i]==k)i++;int h[10];ungap(k,h);int lo=99,s=0;for(int j=0;j<10;j++)lo=min(lo,h[j]),s+=h[j];u64 b=0;if(!(s&1))b=1ull<<63;else for(int j=0;j<10;j++)for(int e=1;e<=4;e++){int r=h[j]-1-e;if(r>=0&&!(lo&&r))b|=1ull<<(4*j+e-1);}oo.push_back(k);mm.push_back(b);npb+=__builtin_popcountll(b);}while(i<o.size()){oo.push_back(o[i]);mm.push_back(m[i++]);}o.swap(oo);m.swap(mm);}Out&u=O[a];for(size_t i=0;i<o.size();i++)if(m[i]){int s=0;u32 p=0,l=0;for(int j=0;j<10;j++){int d=o[i]>>(4*(9-j))&15;s+=d;if(j<10-LD)p=p*B+d;else l=l*B+d;}int n=s&1,q=(s-n)%10/2*2+n;u.p[q].push_back(p);u.l[q].push_back(l);if(n)u.K[q/2].push_back(m[i]);}});
 printf("%.0fM outlines scored, %.1fM boards of probe outlines, %.1fs\n",pass.load()/1e6,npb.load()/1e6,el());
 // write
 u64 cnt[30]={0};for(int k=0;k<5;k++)for(auto&u:O){cnt[k*6]+=u.l[2*k].size();cnt[k*6+1]+=u.l[2*k].size();cnt[k*6+2]+=u.l[2*k+1].size();for(u64 x:u.K[k])cnt[k*6+3]+=__builtin_popcountll(x);}
 int fd=open(v[1],O_RDWR|O_CREAT|O_TRUNC,0644);if(fd<0){perror(v[1]);return 1;}auto put=[&](const void*p,u64 b,u64 at){const char*q=(const char*)p;while(b){ssize_t r=pwrite(fd,q,min<u64>(b,1u<<30),at);if(r<=0){perror("write");exit(1);}b-=r;q+=r;at+=r;}};
 u64 hd[6]={0x5e710,(u64)B,(u64)LD,np,(u64)max(SM,PSP),(u64)max(CM,PCM)};put(hd,48,0);put(cnt,240,48);u64 at=288,jobs[10][4];for(int q=0;q<10;q++){u64 ns=cnt[q/2*6+(q&1)*2];jobs[q][0]=at;if(!ns)continue;at+=((np+1ull)*4+7)/8*8;jobs[q][1]=at;at+=(ns*2+7)/8*8;if(q&1){jobs[q][2]=at;at+=((ns+1)*4+7)/8*8;jobs[q][3]=at;at+=ns*8;}}if(ftruncate(fd,at)){perror("size");return 1;}
 vector<std::thread> ts;for(int q=0;q<10;q++)ts.emplace_back([&,q]{u64 ns=cnt[q/2*6+(q&1)*2];if(!ns)return;vector<u32> P(np+1ull,0);u64 x=0;for(auto&u:O){for(u32 p:u.p[q])P[p+1]++;put(u.l[q].data(),u.l[q].size()*2,jobs[q][1]+x*2);if(q&1)put(u.K[q/2].data(),u.K[q/2].size()*8,jobs[q][3]+x*8);x+=u.l[q].size();}for(u32 p=0;p<np;p++)P[p+1]+=P[p];put(P.data(),P.size()*4,jobs[q][0]);if(q&1){vector<u32> o(ns+1);u64 z=0;x=0;for(auto&u:O)for(u64 k:u.K[q/2]){o[x++]=z;z+=__builtin_popcountll(k);}o[x]=z;put(o.data(),o.size()*4,jobs[q][2]);}});for(auto&t:ts)t.join();close(fd);
 u64 g0=0,g1=0,o1=0;for(int k=0;k<5;k++){g0+=cnt[k*6+1];o1+=cnt[k*6+2];g1+=cnt[k*6+3];}printf("%s: %llu boards (gap-free %llu, one gap %llu on %llu outlines), %.2f GB, %.1fs\n",v[1],g0+g1,g0,g1,o1,at/1e9,el());}

// Shared by the CPU build and the CUDA build: board arithmetic, tables, and every parallel step as a functor f(index).
// Only plain integer work, so both builds must give identical numbers.
#pragma once
#if defined(__CUDACC__)
#define HD __host__ __device__ __forceinline__
#else
#define HD inline
#endif
typedef unsigned long long u64; typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8; typedef signed char i8;
const int HM=16; const u32 INF=0x3fffffff, NEWC=1000, NONE=0xffffffffu; const int MAXK=40;
HD int clz32(u32 v){
#if defined(__CUDA_ARCH__)
 return __clz(v);
#else
 return v?__builtin_clz(v):32;
#endif
}
HD int top(u32 v){return 32-clz32(v);}
HD int popc(u32 v){
#if defined(__CUDA_ARCH__)
 return __popc(v);
#else
 return __builtin_popcount(v);
#endif
}
HD u64 cas64(u64*p,u64 a,u64 b){ // returns the old value
#if defined(__CUDA_ARCH__)
 return atomicCAS(p,a,b);
#else
 __atomic_compare_exchange_n(p,&a,b,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);return a;
#endif
}
HD u64 load64(const u64*p){
#if defined(__CUDA_ARCH__)
 return *(const volatile u64*)p;
#else
 return __atomic_load_n(p,__ATOMIC_ACQUIRE);
#endif
}
HD u32 inc32(u32*p){
#if defined(__CUDA_ARCH__)
 return atomicAdd(p,1u);
#else
 return __atomic_fetch_add(p,1u,__ATOMIC_RELAXED);
#endif
}
HD void fence(){
#if defined(__CUDA_ARCH__)
 __threadfence();
#else
 __atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
}
HD void put8(u8*p,u8 v){
#if defined(__CUDA_ARCH__)
 *p=v;
#else
 __atomic_store_n(p,v,__ATOMIC_RELAXED);
#endif
}
HD u64 mulhi(u64 a,u64 b){
#if defined(__CUDA_ARCH__)
 return __umul64hi(a,b);
#else
 return (u64)(((unsigned __int128)a*b)>>64);
#endif
}
struct Bd{union{struct{u16 c[10];u16 m,pad;};u64 w[3];};}; // column masks (bit k = row k), m = pieces still to come
struct Sh{u8 w,bot[4],len[4];};
struct Met{int g,s,mx,mn;}; struct Par{int W,E,SP,GP,GM,HE,BM,SYM,NP;int first[8];Sh sh[19];};
HD bool eq(const Bd&a,const Bd&b){return a.w[0]==b.w[0]&&a.w[1]==b.w[1]&&a.w[2]==b.w[2];}
HD bool less(const Bd&a,const Bd&b,int W){for(int i=0;i<W;i++)if(a.c[i]!=b.c[i])return a.c[i]<b.c[i];return false;}
HD u64 hashb(const Bd&b){u64 h=0xD6E8FEB86659FD93ull;for(int i=0;i<3;i++){h=(h^b.w[i])*0x9E3779B97F4A7C15ull;h^=h>>29;}h*=0xA24BAED4963EE407ull;h^=h>>32;return h;}
HD int flipm(int m){return (m&7)|(m>>3&1)<<4|(m>>4&1)<<3|(m>>5&1)<<6|(m>>6&1)<<5;}
HD void canon(const Par&P,Bd&b){if(!P.SYM)return;Bd r;r.w[0]=r.w[1]=r.w[2]=0;for(int i=0;i<P.W;i++)r.c[i]=b.c[P.W-1-i];r.m=flipm(b.m);if(less(r,b,P.W)||(!less(b,r,P.W)&&r.m<b.m))b=r;}
HD Met meas(const Par&P,const Bd&b){Met q;q.g=q.s=q.mx=0;q.mn=99;int l=0;for(int i=0;i<P.W;i++){int t=top(b.c[i]);q.g+=t-popc(b.c[i]);if(i)q.s+=t>l?t-l:l-t;l=t;if(t>q.mx)q.mx=t;if(t<q.mn)q.mn=t;}return q;}
HD u32 squash(u32 v,u32 f){u32 o=0;int k=0;for(int y=0;y<HM;y++)if(!(f>>y&1)){o|=(v>>y&1)<<k;k++;}return o;}
// everything about the board that all placements share: tops, covered cells, steps, prefix/suffix ANDs (full rows) and minima
struct Tops{i8 t[12],pm[12],sm[12];u16 pa[12],sa[12];int g,s,mx;};
HD Tops tops(const Par&P,const Bd&b){Tops T;int W=P.W;T.g=T.s=T.mx=0;T.pm[0]=T.sm[W]=99;T.pa[0]=T.sa[W]=0xffff;for(int i=0;i<W;i++){int t=top(b.c[i]);T.t[i]=t;T.g+=t-popc(b.c[i]);if(i){int d=t-T.t[i-1];T.s+=d<0?-d:d;}if(t>T.mx)T.mx=t;T.pm[i+1]=t<T.pm[i]?t:T.pm[i];T.pa[i+1]=T.pa[i]&b.c[i];}for(int i=W-1;i>=0;i--){T.sm[i]=T.t[i]<T.sm[i+1]?T.t[i]:T.sm[i+1];T.sa[i]=T.sa[i+1]&b.c[i];}return T;}
// Drop shape s at column x. False if it does not fit, or if it clears nothing and leaves more than glim covered cells. Writes measurements, and the board if o is given.
HD bool drop(const Par&P,const Bd&b,const Tops&T,const Sh&s,int x,int glim,Met&q,Bd*o){int y=0,w=s.w;for(int i=0;i<w;i++){int d=T.t[x+i]-s.bot[i];if(d>y)y=d;}
 u32 f=T.pa[x]&T.sa[x+w];int g=T.g,l=x?T.t[x-1]:0,ol=l,r=T.s,mx=T.mx,mn=T.pm[x]<T.sm[x+w]?T.pm[x]:T.sm[x+w];
 for(int i=0;i<w;i++){int lo=y+s.bot[i],t=T.t[x+i],n=lo+s.len[i];if(n>HM)return false;f&=b.c[x+i]|((1u<<s.len[i])-1)<<lo;g+=lo-t;if(x+i){int d=n-l,e=t-ol;r+=(d<0?-d:d)-(e<0?-e:e);}l=n;ol=t;if(n>mx)mx=n;if(n<mn)mn=n;}
 if(!f&&g>glim)return false;if(x+w<P.W){int t=T.t[x+w],d=t-l,e=t-ol;r+=(d<0?-d:d)-(e<0?-e:e);}q.g=g;q.s=r;q.mx=mx;q.mn=mn;
 if(!o&&!f)return true;Bd n=b;for(int i=0;i<w;i++)n.c[x+i]|=((1u<<s.len[i])-1)<<(y+s.bot[i]);if(f){for(int i=0;i<P.W;i++)n.c[i]=squash(n.c[i],f);q=meas(P,n);}if(o)*o=n;return true;}
HD int score(const Met&q){return q.g*7+q.s*2+q.mx;} // small = good; only decides which replies the beam keeps and which new board is asked for
HD bool endok(const Par&P,const Met&q){return q.g<=P.GP&&q.s<=P.E&&q.mx-q.mn<=P.SP&&q.mx<=P.HE;}
// best N replies to piece p, `left` pieces to come afterwards. key = score<<16 | shape<<4 | column
HD int kids(const Par&P,const Bd&b,int p,int left,int N,u32*key){Tops T=tops(P,b);int n=0,gl=P.GP+3*left<P.GM?P.GP+3*left:P.GM;for(int a=P.first[p];a<P.first[p+1];a++)for(int x=0;x+P.sh[a].w<=P.W;x++){Met q;if(!drop(P,b,T,P.sh[a],x,gl,q,0))continue;if(q.g>gl||q.s>P.E+6*left)continue;u32 k=(u32)score(q)<<16|a<<4|x;if(n==N){if(k>=key[n-1])continue;n--;}int j=n++;while(j&&key[j-1]>k){key[j]=key[j-1];j--;}key[j]=k;}return n;}
HD Bd apply(const Par&P,const Bd&b,int p,u32 key){Bd o;Met q;drop(P,b,tops(P,b),P.sh[key>>4&0xfff],key&15,999,q,&o);o.m=b.m&~(1<<p);return o;}
// Set K, exact: 16-byte slots, the whole end board packed in hb bits per column (hb*W<=120), 2 status bits (1 open, 2 solved, 3 lost), linear probing.
struct Kt{u64*t;u64 n;int W,hb;};
struct Kk{u64 a,b,i;};
HD Kk kpack(const Kt&K,const Bd&x){Kk k;k.a=k.b=0;int s=0;for(int i=0;i<K.W;i++,s+=K.hb){u64 v=x.c[i];if(s<64){k.a|=v<<s;if(s+K.hb>64)k.b|=v>>(64-s);}else k.b|=v<<(s-64);}k.b<<=2;u64 h=(k.a^0xD6E8FEB86659FD93ull)*0x9E3779B97F4A7C15ull;h^=h>>29;h=(h^k.b)*0xA24BAED4963EE407ull;h^=h>>32;h*=0x9FB21C651E98DF25ull;k.i=mulhi(h,K.n);return k;}
HD u64 kfind(const Kt&K,const Bd&x){Kk k=kpack(K,x);for(u64 i=k.i;;){u64 b=K.t[2*i+1];if(!b)return ~0ull;if((b&~3ull)==k.b&&K.t[2*i]==k.a)return i;if(++i==K.n)i=0;}}
HD int kstat(const Kt&K,const Bd&x){u64 i=kfind(K,x);return i==~0ull?0:(int)(K.t[2*i+1]&3);}
// last piece q: 0 if some reply ends in K, else the price of the best allowed new board (grow), else INF
HD u32 last(const Par&P,const Kt&K,const Bd&b,int p,int grow,Bd*best){Tops T=tops(P,b);u32 be=INF;for(int a=P.first[p];a<P.first[p+1];a++)for(int x=0;x+P.sh[a].w<=P.W;x++){Met q;if(!drop(P,b,T,P.sh[a],x,P.GP,q,0)||!endok(P,q))continue;Bd o;drop(P,b,T,P.sh[a],x,P.GP,q,&o);o.m=0;canon(P,o);int st=kstat(K,o);if(st==1||st==2)return 0;if(st==3||!grow)continue;u32 e=NEWC+score(q);if(e<be){be=e;if(best)*best=o;}}return be;}
// last two pieces, p named first: tries the replies ranked fr..to-1, no storage
HD u32 pairv(const Par&P,const Kt&K,const Bd&b,int p,int grow,int fr,int to,int*more,Bd*best){u32 key[MAXK];int n=kids(P,b,p,1,to,key);*more=n==to;u32 be=INF;for(int j=fr;j<n;j++){Bd o=apply(P,b,p,key[j]),z;int q=31-clz32(o.m);u32 e=last(P,K,o,q,grow,best?&z:0);if(e<be){be=e;if(best)*best=z;}if(!be)break;}return be;}
HD int nth(int m,int k){while(k--)m&=m-1;return 31-clz32(m&-m);}
// ---- parallel steps ----
struct FillF{u64*t;HD void operator()(u64 i)const{t[i]=0;}};
struct ExpandF{Par P;const Bd*S;int cnt,N;Bd*cand;HD void operator()(u64 t)const{const Bd&b=S[t/cnt];int p=nth(b.m,t%cnt);u32 key[MAXK];int n=kids(P,b,p,cnt-1,N,key);for(int j=0;j<N;j++){Bd o;if(j<n){o=apply(P,b,p,key[j]);canon(P,o);}else o.w[0]=o.w[1]=o.w[2]=0;cand[t*N+j]=o;}}};
struct DedupF{const Bd*cand;u64*tab;u64 tn;u32*rep,*id,*cnt;HD void operator()(u64 c)const{const Bd b=cand[c];if(!b.m){rep[c]=NONE;return;}u64 h=hashb(b),v=(h<<32)|(u32)(c+1),i=mulhi(h,tn);for(;;){u64 x=load64(tab+i);if(!x){x=cas64(tab+i,0,v);if(!x){rep[c]=(u32)c;id[c]=inc32(cnt);return;}}if((x>>32)==(v>>32)){u32 r=(u32)x-1;if(eq(cand[r],b)){rep[c]=r;return;}}if(++i==tn)i=0;}}};
struct LinkF{const Bd*cand;const u32*rep,*id;u32*link;Bd*S;HD void operator()(u64 c)const{u32 r=rep[c];if(r==NONE){link[c]=NONE;return;}link[c]=id[r];if(r==c)S[id[c]]=cand[c];}};
struct PairF{Par P;Kt K;const Bd*S;int grow,fr,to;const u32*list;u32*pc,*nlist,*cnt;HD void operator()(u64 i)const{u32 t=list?list[i]:(u32)i;const Bd&b=S[t/2];int more;u32 e=pairv(P,K,b,nth(b.m,t&1),grow,fr,to,&more,0);if(list&&pc[t]<e)e=pc[t];pc[t]=e;if(e&&more&&to<MAXK)nlist[inc32(cnt)]=t;}};
struct PairSumF{const u32*pc;u32*cost;HD void operator()(u64 i)const{u32 e=pc[2*i]+pc[2*i+1];cost[i]=e<INF?e:INF;}};
struct BackF{const u32*link,*down;int cnt,N;u32*cost;HD void operator()(u64 i)const{u32 sum=0;for(int s=0;s<cnt;s++){u32 be=INF;const u32*l=link+(i*cnt+s)*N;for(int j=0;j<N&&l[j]!=NONE;j++){u32 e=down[l[j]];if(e<be){be=e;if(!be)break;}}if(be>=INF){sum=INF;break;}sum+=be;if(sum>=INF){sum=INF;break;}}cost[i]=sum;}};
struct RootF{const u32*cost;u8*mark;HD void operator()(u64 i)const{mark[i]=cost[i]>0&&cost[i]<INF;}};
struct ZeroF{u8*t;HD void operator()(u64 i)const{t[i]=0;}};
struct MarkF{const u8*mark;const u32*link,*down;int cnt,N;u8*dm;HD void operator()(u64 i)const{if(!mark[i])return;for(int s=0;s<cnt;s++){u32 be=INF,w=NONE;const u32*l=link+(i*cnt+s)*N;for(int j=0;j<N&&l[j]!=NONE;j++){u32 e=down[l[j]];if(e<be){be=e;w=l[j];}}if(be&&w!=NONE)put8(dm+w,1);}}};
struct EmitF{Par P;Kt K;const Bd*S;const u8*mark;const u32*pc;Bd*out;u32 cap;u32*cnt;HD void operator()(u64 t)const{if(!mark[t/2]||!pc[t])return;const Bd&b=S[t/2];int more;Bd z;u32 e=pairv(P,K,b,nth(b.m,t&1),1,0,MAXK,&more,&z);if(!e||e>=INF)return;u32 i=inc32(cnt);if(i<cap)out[i]=z;}};
struct NewF{Kt K;const Bd*b;const u8*st;HD void operator()(u64 i)const{Kk k=kpack(K,b[i]);for(u64 j=k.i;;){if(!load64(K.t+2*j+1)&&!cas64(K.t+2*j+1,0,k.b|st[i])){K.t[2*j]=k.a;return;}if(++j==K.n)j=0;}}}; // boards must be distinct and absent
struct SetF{Kt K;const Bd*b;const u8*st;HD void operator()(u64 i)const{u64 j=kfind(K,b[i]);if(j!=~0ull)K.t[2*j+1]=(K.t[2*j+1]&~3ull)|st[i];}}; // boards must be present
// ==== lanes: many independent searches, each a stack in global memory that advances one small uniform step at a time; no recursion ====
// Shared memo: lossy, 4 ways of 16 bytes per 64-byte line, no locks. Word y = 38 hash bits | 24 stamp bits | value (1 wins, 2 lost); word x = other hash ^ y,
// so a line torn by two writers does not match. 102 hash bits. Wins stay valid until a board is deleted, losses until one is added (stamps).
struct Memo{u64*t;u64 n;u32 stamp,okwin,oklose;};
struct Mk{u64 a,b,i;};
HD Mk mkey(const Memo&M,const Bd&b){Mk k;u64 g=0x8CB92BA72F3D8DD7ull,h=hashb(b);for(int i=0;i<3;i++){g=(g^b.w[i])*0xD1342543DE82EF95ull;g^=g>>32;}k.a=h;k.b=g&~0x3ffffffull;k.i=mulhi((h^g)*0x9FB21C651E98DF25ull,M.n)*8;return k;}
HD int mget(const Memo&M,const Mk&k){for(int w=0;w<4;w++){u64 y=load64(M.t+k.i+2*w+1);if((y&~0x3ffffffull)!=k.b||(load64(M.t+k.i+2*w)^y)!=k.a)continue;int v=y&3;u32 s=(u32)(y>>2)&0xffffff;if(v&&s>=(v==1?M.okwin:M.oklose))return v;}return 0;}
HD void store64(u64*p,u64 v){
#if defined(__CUDA_ARCH__)
 *(volatile u64*)p=v;
#else
 __atomic_store_n(p,v,__ATOMIC_RELAXED);
#endif
}
HD void mput(const Memo&M,const Mk&k,int v){int w=(int)(k.a&3);for(int i=0;i<4;i++){u64 y=load64(M.t+k.i+2*i+1);u32 s=(u32)(y>>2)&0xffffff;if(!(y&3)||s<((y&3)==1?M.okwin:M.oklose)){w=i;break;}}u64 y=k.b|(u64)M.stamp<<2|v;store64(M.t+k.i+2*w,k.a^y);store64(M.t+k.i+2*w+1,y);}
struct Node{Bd b;u16 key[34];u8 n,j,pi,gen;}; // position, replies to the current piece (best first), how many, next one, which piece, list ready?
struct Lane{Node s[6];int d;u32 root,work,pad;}; // d<0: idle
HD int piece(int m,int i){ // S Z O T J L I: the awkward ones first
 const u32 od=0x0652143u;for(int k=0;k<7;k++){int p=od>>(4*k)&7;if(m>>p&1&&!i--)return p;}return -1;}
struct LaneF{Par P;Kt K;Memo M;Lane*L;const Bd*roots;u32 n;u32*next,*done;u8*val;u32*wk;int steps,beam;u32 cap;
 HD void operator()(u64 li)const{Lane&l=L[li];int d=l.d;u32 work=l.work;
  for(int it=0;it<steps;it++){
   if(d<0){if(*(volatile u32*)next>=n)break;u32 r=inc32(next);if(r>=n)break;l.root=r;work=0;d=0;l.s[0].b=roots[r];l.s[0].b.m=P.BM;l.s[0].pi=l.s[0].gen=0;}
   Node&a=l.s[d];int left=P.NP-d-1,p=piece(a.b.m,a.pi); // left = pieces to come after this one
   if(!a.gen){u32 key[MAXK];int k=kids(P,a.b,p,left,beam,key);for(int i=0;i<k;i++)a.key[i]=(u16)key[i];a.n=k;a.j=0;a.gen=1;}
   int res=0; // 1: this piece is answered, 2: this reply fails
   if(a.j<a.n){Bd o=apply(P,a.b,p,a.key[a.j]);work++;
    if(left==1)res=last(P,K,o,31-clz32(o.m),0,0)?2:1;
    else{canon(P,o);Mk k=mkey(M,o);res=mget(M,k);if(!res){d++;l.s[d].b=o;l.s[d].pi=l.s[d].gen=0;}}}
   else res=3;
   if(work>=cap&&res!=1){val[l.root]=3;wk[l.root]=work;inc32(done);d=-1;continue;}
   // settle: may close several levels at once
   while(res){Node&c=l.s[d];if(res==1){c.pi++;c.gen=0;if(c.pi<P.NP-d)break;}else if(res==2){c.j++;break;}
    int v=res==3?2:1;if(!d){val[l.root]=v;wk[l.root]=work;inc32(done);d=-1;break;}mput(M,mkey(M,c.b),v);d--;res=v;}
  }l.d=d;l.work=work;}};
struct IdleF{Lane*L;HD void operator()(u64 i)const{L[i].d=-1;L[i].work=0;}};

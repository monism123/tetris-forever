// Forward walk: from the empty board, one good reply per (board, pieces left, piece sent), read off the engine's words. Prefers replies already in the table.
// Record: u64 board name (heights 4 bits each, up to 3 gaps as (column+1)<<4|row), u8 mask of pieces left, u8 reply[7] = shape number*10+column, 255 = piece not in the bag.
static u8 SHP[19];
struct WB{u16 c[10];};
static int wtop(u32 v){return v?32-__builtin_clz(v):0;}
static u64 wname(const WB&b){u64 k=0,g=0;int n=0;for(int i=0;i<10;i++){int h=wtop(b.c[i]);if(h>15)return ~0ull;k|=(u64)h<<(4*i);u32 u=((1u<<h)-1)&~b.c[i];while(u){if(n==3)return ~0ull;int r=__builtin_ctz(u);u&=u-1;g|=(u64)((i+1)<<4|r)<<(8*n++);}}return k|g<<40;}
static WB wun(u64 k){WB b;for(int i=0;i<10;i++)b.c[i]=(1u<<(k>>(4*i)&15))-1;for(u64 g=k>>40;g;g>>=8)b.c[(g>>4&15)-1]&=~(1u<<(g&15));return b;}
static bool wput(const WB&b,const Sh&s,int x,WB&o){int y=0;for(int i=0;i<s.w;i++)y=std::max(y,wtop(b.c[x+i])-s.bot[i]);o=b;for(int i=0;i<s.w;i++){if(y+s.bot[i]+s.len[i]>16)return false;o.c[x+i]|=((1u<<s.len[i])-1)<<(y+s.bot[i]);}u32 f=0xffff;for(int i=0;i<10;i++)f&=o.c[i];while(f){int r=31-__builtin_clz(f);f^=1u<<r;for(int i=0;i<10;i++){u32 v=o.c[i];o.c[i]=(v&((1u<<r)-1))|(v>>(r+1)<<r);}}return true;}
struct Chain{int e;vector<u8> Y[8],Mk[8];vector<u32> al7,K;};
struct St{u64 k;u8 b;};struct Rec{u64 k;u8 m,h[7];};
static long walk(std::map<int,Chain>&CH,vector<int>*M,const int*pos,const int*nb,const char*out,double lim){double t0=now();const Fam&F0=SC[0].F;std::map<int,vector<u32>> R;std::map<int,vector<u64>> todo;for(auto&q:CH){for(int j=1;j<7;j++)q.second.Mk[j].assign(q.second.Y[j].size(),0);}for(auto&q:CH)R[q.second.e].assign(q.second.K.size(),0);
 u64 nst=0,nroot=0,bad=0,lost=0;FILE*fo=fopen(out,"wb");std::mutex mu;
 {R[0][0]|=1;todo[0].push_back(0);nroot=1;} // the empty board = slot 0 of class 0
 for(bool any=true;any&&now()-t0<lim;){any=false;for(auto&q:CH){int x=q.first;Chain&C=q.second;vector<u64> rt;{auto&td=todo[x];size_t bt=getenv("BATCH")?atoll(getenv("BATCH")):1000000000,tk=std::min(bt,td.size());rt.assign(td.begin(),td.begin()+tk);td.erase(td.begin(),td.begin()+tk);}if(rt.empty())continue;any=true;vector<St> cur;for(u64 k:rt)cur.push_back({k,0});
   for(int j=7;j>=1;j--){int cl=((C.e-4*(j-1))%10+10)%10,own=((C.e-4*j)%10+10)%10;const Fam&F=SC[cl].F;const Dat&Q=SC[cl].Q;vector<St> nx;std::atomic<size_t> it{0};vector<std::thread> ts;nst+=cur.size();
    for(int t=0;t<12;t++)ts.emplace_back([&]{vector<St> my;vector<Rec> rec;u64 mybad=0,mylost=0;for(;;){size_t a=it.fetch_add(64);if(a>=cur.size())break;for(size_t i=a;i<std::min(cur.size(),a+64);i++){WB b=wun(cur[i].k);int m=M[j][cur[i].b];Rec rc;rc.k=cur[i].k;rc.m=m;memset(rc.h,255,7);
        auto slot=[&](const WB&o,const Fam&F1,const Dat&Q1,bool&mr)->i64{i8 h[10];u8 gc[3],gr[3];int n=0;for(int c=0;c<10;c++){h[c]=wtop(o.c[c]);u32 u=((1u<<h[c])-1)&~o.c[c];while(u){if(n>=F1.G)return -1;gc[n]=c;gr[n++]=__builtin_ctz(u);u&=u-1;}}Tg tg;if(!target(F1,Q1,h,tg))return -1;mr=tg.mir;return rankg(F1,Q1,tg,gc,gr,0,n);};
        if(j==7){bool mr;i64 s=slot(b,SC[own].F,SC[own].Q,mr);if(s<0||!(C.al7[s>>5]>>(s&31)&1)){mybad++;continue;}}
        for(int p=0;p<7;p++)if(m>>p&1){int r=m&~(1<<p);long bs=1l<<60;i64 bsl=-1;int bq=0,bh=0;u64 bk=0;int l=0;for(int sh=0;sh<19;sh++){if(SHP[sh]!=p)continue;const Sh&s=F0.sh[sh];for(int xx=0;xx+s.w<=10;xx++){WB o;if(!wput(b,s,xx,o))continue;bool mr=false;i64 z=slot(o,F,Q,mr);if(z<0)continue;int r2=mr?((r&7)|(r>>3&1)<<4|(r>>4&1)<<3|(r>>5&1)<<6|(r>>6&1)<<5):r,qb=pos[r2];bool mk;if(j>1){u64 by=z*nb[j-1]+(qb>>3);if(!(C.Y[j-1][by]>>(qb&7)&1))continue;mk=__atomic_load_n(&C.Mk[j-1][by],__ATOMIC_RELAXED)>>(qb&7)&1;}else{if(!(C.K[z>>5]>>(z&31)&1))continue;mk=__atomic_load_n(&R[cl][z>>5],__ATOMIC_RELAXED)>>(z&31)&1;}
             i8 h[10];int gp=0;for(int c=0;c<10;c++){h[c]=wtop(o.c[c]);gp+=h[c]-__builtin_popcount(o.c[c]);}long sc=mk?-1000000:0;sc+=rghc(F,h)*4+gp*20;for(int c=0;c<10;c++)sc+=h[c]>6?h[c]:0;if(sc<bs){bs=sc;bsl=z;bq=qb;bh=l*10+xx;if(mr){WB w;for(int c=0;c<10;c++)w.c[c]=o.c[9-c];bk=wname(w);}else bk=wname(o);}}l++;}
          if(bsl<0){mylost++;continue;}rc.h[p]=bh;
          if(j>1){u64 by=bsl*nb[j-1]+(bq>>3);if(!(__atomic_fetch_or(&C.Mk[j-1][by],(u8)(1<<(bq&7)),__ATOMIC_RELAXED)>>(bq&7)&1))my.push_back({bk,(u8)bq});}else if(!(__atomic_fetch_or(&R[cl][bsl>>5],1u<<(bsl&31),__ATOMIC_RELAXED)>>(bsl&31)&1))my.push_back({bk,0});}
        rec.push_back(rc);if(rec.size()>60000){std::lock_guard<std::mutex> g(mu);fwrite(rec.data(),16,rec.size(),fo);rec.clear();}}}
      std::lock_guard<std::mutex> g(mu);fwrite(rec.data(),16,rec.size(),fo);nx.insert(nx.end(),my.begin(),my.end());bad+=mybad;lost+=mylost;});
    for(auto&t:ts)t.join();cur.swap(nx);}
   nroot+=cur.size();for(auto&s:cur){int y=-1;for(auto&z:CH)if(((z.second.e-28)%10+10)%10==C.e)y=z.first;todo[y].push_back(s.k);}
   static double tpr=0;if(now()-tpr>10){tpr=now();size_t left=0;for(auto&z:todo)left+=z.second.size();printf("  waiting %zu |",left);printf("  walk %.0fs: chain into class %d, %zu boards in, %zu new boards; total %llu bag starts, %llu states, no answer %llu, lost %llu\n",now()-t0,C.e,rt.size(),cur.size(),nroot,nst,bad,lost);}}}
 fclose(fo);bool open=false;for(auto&q:todo)open|=!q.second.empty();printf("WALK %s: %llu bag starts, %llu states, no answer %llu, lost %llu, %.0fs\n",open?"OUT OF TIME":bad||lost?"HAS HOLES":"CLOSED",nroot,nst,bad,lost,now()-t0);return bad+lost;}


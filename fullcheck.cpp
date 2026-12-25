// Complete check of a strategy table. Uses only the claim, not the replies stored in it.
// Record, 16 bytes: u64 board name, u8 pieces left (bit 0..6 = I O T S Z J L), 7 bytes that are ignored here.
// Board name: column heights, 4 bits each from the left, then up to 3 gaps of 8 bits: (column+1)*16+row, 0 = none.
// Passes only if: the empty board with all 7 pieces is listed, and for EVERY record and EVERY piece left some straight drop
// (no cell above row 20 before clearing) gives a board that is listed, or whose mirror image is listed with S/Z and J/L swapped,
// with that piece gone; an empty bag counts as a full one. Then the player never loses: no hold, no preview, any order.
// fullcheck FILE [THREADS] [BREAK]   BREAK=n: control, forget every n-th record; must fail
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <thread>
#include <atomic>
#include <array>
#include <algorithm>
#include <string>
typedef unsigned long long u64; typedef std::array<int,24> Rows; const int FULL=1023;
struct Rec{u64 k;unsigned char m,h[7];};
static std::vector<std::vector<int>> SH[7];
static void shapes(){ // rows from the bottom, leftmost cell = 1
 std::vector<std::vector<int>> base={{15},{3,3},{7,2},{3,6},{6,3},{7,1},{7,4}}; // I O T S Z J L
 for(int p=0;p<7;p++){auto g=base[p];for(int t=0;t<4;t++){if(std::find(SH[p].begin(),SH[p].end(),g)==SH[p].end())SH[p].push_back(g);
   int w=0;for(int r:g)while(r>>w)w++;int hgt=g.size();std::vector<int> n(w,0);for(int y=0;y<hgt;y++)for(int x=0;x<w;x++)if(g[y]>>x&1)n[w-1-x]|=1<<y;g=n;}}}
static Rows rows(u64 k){Rows r{};for(int c=0;c<10;c++)for(int y=0;y<(int)(k>>(4*c)&15);y++)r[y]|=1<<c;for(u64 g=k>>40;g;g>>=8){int c=(int)(g>>4&15)-1,y=g&15;r[y]&=~(1<<c);}return r;}
static bool name(const Rows&r,u64&k){k=0;u64 g=0;int n=0;for(int c=0;c<10;c++){int h=0;for(int y=0;y<24;y++)if(r[y]>>c&1)h=y+1;if(h>15)return false;k|=(u64)h<<(4*c);for(int y=0;y<h;y++)if(!(r[y]>>c&1)){if(n==3)return false;g|=(u64)((c+1)*16+y)<<(8*n++);}}k|=g<<40;return true;}
static Rows flip(const Rows&r){Rows o{};for(int y=0;y<24;y++)for(int c=0;c<10;c++)if(r[y]>>c&1)o[y]|=1<<(9-c);return o;}
static bool dropit(const Rows&r,const std::vector<int>&g,int x,Rows&o){int n=g.size();for(int v:g)if((v<<x)>FULL)return false;int y=20;auto hit=[&](int at){if(at<0)return true;for(int i=0;i<n;i++)if(r[at+i]&(g[i]<<x))return true;return false;};if(hit(y))return false;while(!hit(y-1))y--;if(y+n>20)return false;Rows t=r;for(int i=0;i<n;i++)t[y+i]|=g[i]<<x;o=Rows{};int k=0;for(int i=0;i<24;i++)if(t[i]!=FULL)o[k++]=t[i];return true;}
static int swapm(int m){int o=m&7;if(m&8)o|=16;if(m&16)o|=8;if(m&32)o|=64;if(m&64)o|=32;return o;}
static std::vector<u64> HK;static std::vector<unsigned char> HM;static u64 M1;static u64 mixh(u64 k,int m){k=k*0x9E3779B97F4A7C15ull+m*0xD6E8FEB86659FD93ull;k^=k>>32;k*=0xD6E8FEB86659FD93ull;return k^k>>32;}
static bool has(u64 k,int m){for(u64 i=mixh(k,m)&M1;HM[i];i=(i+1)&M1)if(HK[i]==k&&HM[i]==m)return true;return false;}
int main(int c,char**v){shapes();int nt=0;for(int p=0;p<7;p++)nt+=SH[p].size();if(nt!=19){puts("shape table wrong");return 1;}FILE*f=fopen(v[1],"rb");if(!f){perror(v[1]);return 1;}fseek(f,0,SEEK_END);u64 n=ftell(f)/16;rewind(f);std::vector<Rec> R(n);if(fread(R.data(),16,n,f)!=n)return 1;fclose(f);int th=c>2?atoi(v[2]):8;u64 br=c>3?atoll(v[3]):0;
 u64 z=1024;while(z<n*2)z*=2;M1=z-1;HK.assign(z,0);HM.assign(z,0);u64 starts=0,dup=0;for(u64 i=0;i<n;i++){if(br&&i%br==br-1)continue;if(!R[i].m||R[i].m>127){puts("bad record");return 1;}Rows t=rows(R[i].k);u64 k;if(!name(t,k)||k!=R[i].k){puts("a name does not mean what it says");return 1;}for(int y=0;y<24;y++)if(t[y]==FULL){puts("full row in table");return 1;}if(has(R[i].k,R[i].m)){dup++;continue;}u64 h=mixh(R[i].k,R[i].m)&M1;while(HM[h])h=(h+1)&M1;HK[h]=R[i].k;HM[h]=R[i].m;starts+=R[i].m==127;}
 printf("records %llu, repeated %llu, with a full bag %llu\n",n,dup,starts);bool em=has(0,127);printf("empty board with a full bag listed: %s\n",em?"yes":"NO");
 std::atomic<u64> it{0},bad{0},asked{0};std::vector<std::thread> ts;for(int t=0;t<th;t++)ts.emplace_back([&]{u64 q=0;for(;;){u64 a=it.fetch_add(4096);if(a>=n)break;for(u64 i=a;i<std::min(n,a+4096);i++){Rows r=rows(R[i].k);for(int p=0;p<7;p++)if(R[i].m>>p&1){q++;int m=R[i].m&~(1<<p);if(!m)m=127;bool ok=false;for(auto&g:SH[p]){for(int x=0;x<10&&!ok;x++){Rows o;if(!dropit(r,g,x,o))continue;u64 k;if(!name(o,k))continue;ok=has(k,m);if(!ok&&name(flip(o),k))ok=has(k,swapm(m));}if(ok)break;}if(!ok&&bad++<3){printf("NO ANSWER: board %llx, left %d, piece %d\n",R[i].k,R[i].m,p);}}}}asked+=q;});for(auto&t:ts)t.join();
 printf("%llu questions (board, pieces left, next piece), %llu without an answer\n%s\n",(u64)asked,(u64)bad,!bad&&em?"PASS: from the empty board the player never loses":"FAIL");return bad||!em;}

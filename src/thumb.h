#pragma once
// The picture of a song for the driver display (under.h), out of the JPEG that the phone gave: a PNG of 72 by 72, clear but for a
// smaller cover at its right, a little below its upper edge. The strip under the map grows with the picture: with one of 100, as the radio makes
// them, it was 112 high by photos from the car, with "Position" in it 93, so 12 more than what is in it. Up to 81 it should stay as it is. Of each block of 8 by 8 only the means of its four quarters are worked out: a cover of 600
// becomes one of 150 first, without a whole decoder. Baseline ones, and progressive ones with one mean a block. Grey or colour.
namespace thumb {
enum : unsigned { Side=160, Whole=72, Cover=52, Above=8, Line=1+Whole*4, Room=Whole*Line*9/8+100, Wide=(Side+4)*2 };       // blocks at most; the PNG, the cover in it, what is clear above it, a line of it, in bytes, all of it
struct Codes { unsigned char many[17],value[256]; bool there; };
struct Part { unsigned id,h,v,table,dc,ac,wide; int last; };
static Codes codes[2][4]; static unsigned scale[4][5]; static Part part[3];
static short mean[3][Wide*Wide];
static const unsigned char *at,*end; static unsigned bits,left; static bool spent;
static unsigned bit() {
    if(!left) {
        unsigned b=0;
        if(at>=end || (at[0]==0xff && (at+1>=end || at[1]))) spent=true;       // a marker, or the end: zeros from here on
        else { b=*at++; if(b==0xff) ++at; }
        bits=b; left=8;
    }
    return bits>>--left&1;
}
static int number(unsigned n) { int v=0; for(unsigned i=0;i<n;i++) v=v*2+(int)bit(); return n && v<1<<(n-1) ? v-(1<<n)+1 : v; }
static unsigned symbol(const Codes &c) {
    int code=0,first=0; unsigned index=0;
    for(unsigned n=1;n<=16;n++) {
        code=code*2+(int)bit(); const int many=c.many[n];
        if(code>=first && code-first<many) return c.value[index+(unsigned)(code-first)];
        index+=(unsigned)many; first=(first+many)*2;
    }
    spent=true;
    return 0;
}
static unsigned char byte(int v) { return (unsigned char)(v<0 ? 0 : v>255 ? 255 : v); }
static short sample(long long v) { return (short)(v<-32768 ? -32768 : v>32767 ? 32767 : v); }
// ---- the PNG: packed as simply as can be, with the fixed codes, and only what is clear is told as "the same again"
static unsigned char pixel[Whole*Line],*out; static unsigned held,many;
static void four(unsigned v) { for(int i=24;i>=0;i-=8) *out++=(unsigned char)(v>>i); }
static unsigned char *begin(const char *name) { four(0); memcpy(out,name,4); out+=4; return out-4; }
static void finish(unsigned char *from) {
    const unsigned n=(unsigned)(out-from)-4; unsigned c=~0u;
    for(const unsigned char *p=from;p<out;p++) { c^=*p; for(int k=0;k<8;k++) c=c>>1^(c&1 ? 0xedb88320u : 0u); }
    four(~c); for(int i=0;i<4;i++) from[i-4]=(unsigned char)(n>>(24-i*8));
}
static void put(unsigned v,unsigned n) { for(unsigned i=0;i<n;i++) { held|=(v>>i&1)<<many; if(++many==8) { *out++=(unsigned char)held; held=many=0; } } }
static void code(unsigned v,unsigned n) { while(n--) put(v>>n&1,1); }
static void letter(unsigned v) { if(v<144) code(0x30+v,8); else if(v<256) code(0x190+v-144,9); else if(v<280) code(v-256,7); else code(0xc0+v-280,8); }
// The byte before n times more, 3 to 258
static void again(unsigned n) {
    if(n==258) { letter(285); code(0,5); return; }
    unsigned bits_=0,first=3,at_=257; while(n>=first+(4u<<bits_)*(bits_ ? 1 : 2)) { first+=(4u<<bits_)*(bits_ ? 1 : 2); at_+=bits_ ? 4 : 8; ++bits_; }
    letter(at_+((n-first)>>bits_)); put((n-first)&((1u<<bits_)-1),bits_); code(0,5);
}
// ---- the JPEG
// Into the pixels, clear before. false: not a picture of a kind we know
static bool draw(const unsigned char *p,unsigned n) {
    if(!p || n<4 || p[0]!=0xff || p[1]!=0xd8) return false;
    const unsigned char *const stop=p+n; unsigned wide=0,high=0,parts=0,most=1,tall=1,again=0; bool later=false;
    auto two=[](const unsigned char *q) { return (unsigned)q[0]<<8|q[1]; };
    memset(codes,0,sizeof codes); memset(scale,0,sizeof scale);
    for(p+=2;;) {
        while(p<stop && *p!=0xff) ++p;
        while(p<stop && *p==0xff) ++p;
        if(stop-p<3) return false;
        const unsigned mark=*p++,size=two(p);
        if(size<2 || size>(unsigned)(stop-p)) return false;
        const unsigned char *q=p+2,*const e=p+size; p=e;
        if(mark==0xdb) while(q<e) { const unsigned t=*q++,each=t>>4 ? 2 : 1; if(t>>4>1 || (t&15)>3 || (unsigned)(e-q)<64*each) return false; for(unsigned i=0;i<5;i++) scale[t&15][i]=each==2 ? two(q+i*2) : q[i]; q+=64*each; }
        else if(mark==0xc4) while(e-q>=17) {
            const unsigned t=*q++; unsigned sum=0,room=1; if(t>>4>1 || (t&15)>3) return false;
            Codes &c=codes[t>>4][t&15]; for(unsigned i=1;i<17;i++) { room*=2; const unsigned count=c.many[i]=*q++; if(count>room) return false; room-=count; sum+=count; }
            if(sum>256 || sum>(unsigned)(e-q)) return false;
            memcpy(c.value,q,sum); c.there=true; q+=sum;
        } else if(mark>=0xc0 && mark<=0xc2) {
            if(parts || size<8 || q[0]!=8) return false;
            later=mark==0xc2; high=two(q+1); wide=two(q+3); parts=q[5];
            if(!wide || !high || wide>Side*8 || high>Side*8 || (parts!=1 && parts!=3) || size<8+3*parts) return false;
            for(unsigned i=0;i<parts;i++) { Part &c=part[i]; c.id=q[6+i*3]; c.h=q[7+i*3]>>4; c.v=q[7+i*3]&15; c.table=q[8+i*3]; c.last=0; if(!c.h || !c.v || c.h>2 || c.v>2 || c.table>3) return false; if(c.h>most) most=c.h; if(c.v>tall) tall=c.v; }
            if(parts==1) part[0].h=part[0].v=most=tall=1;
        } else if(mark==0xdd && size>=4) again=two(q);
        else if(mark==0xda) {
            if(!parts || size<6+2*parts || q[0]!=parts) return false;
            for(unsigned i=0;i<parts;i++) { Part &c=part[i]; if(q[1+i*2]!=c.id) return false; c.dc=q[2+i*2]>>4; c.ac=q[2+i*2]&15; if(c.dc>3 || c.ac>3 || !scale[c.table][0] || !codes[0][c.dc].there || (!later && !codes[1][c.ac].there)) return false; }
            q+=1+2*parts;
            if(later && (q[0] || q[1] || q[2]>>4)) return false;             // the means have to come first
            const unsigned shift=later ? q[2]&15 : 0,across=(wide+most*8-1)/(most*8),down=(high+tall*8-1)/(tall*8);
            if(shift>13) return false;
            at=e; end=stop; left=0; spent=false; unsigned count=0;
            for(unsigned i=0;i<parts;i++) part[i].wide=across*part[i].h;
            for(unsigned y=0;y<down;y++) for(unsigned x=0;x<across;x++,count++) {
                if(again && count && count%again==0) {
                    left=0; spent=false; while(end-at>=2 && !(at[0]==0xff && at[1]>=0xd0 && at[1]<=0xd7)) ++at;
                    if(end-at<2) return false;
                    at+=2; for(auto &c:part) c.last=0;
                }
                for(unsigned i=0;i<parts;i++) for(unsigned b=0;b<part[i].h*part[i].v;b++) {
                    Part &c=part[i]; int ac[5]={0,0,0,0,0}; const unsigned dc=symbol(codes[0][c.dc]);
                    if(spent || dc>11) return false;
                    c.last+=number(dc); if(spent || c.last<-2048 || c.last>2048) return false;
                    if(!later) for(unsigned k=1;k<64;k++) {
                        const unsigned s=symbol(codes[1][c.ac]),length=s&15;
                        if(spent) return false;
                        if(length) { k+=s>>4; if(k>=64 || length>10) return false; const int v=number(length); if(spent) return false; if(k<5) ac[k]=v; }
                        else if(s==0xf0) { if(k+15>=64) return false; k+=15; }
                        else { if(s) return false; break; }
                    }
                    // The first wave across, the first one down, and both: what they add to the mean of a quarter
                    const unsigned *s=scale[c.table]; const long long flat=(long long)c.last*s[0]*(1u<<shift)/8,a=(long long)ac[1]*s[1]*116/1024,d=(long long)ac[2]*s[2]*116/1024,both=(long long)ac[4]*s[4]*105/1024;
                    short *o=mean[i]+((y*c.v+b/c.h)*c.wide*2+x*c.h+b%c.h)*2;
                    o[0]=sample(flat+a+d+both); o[1]=sample(flat-a+d-both); o[c.wide*2]=sample(flat+a-d-both); o[c.wide*2+1]=sample(flat-a-d+both);
                }
            }
            break;
        }
    }
    if(!parts) return false;
    const unsigned w=(wide+3)/4,h=(high+3)/4,most_=wide>high ? wide : high; unsigned dw=wide*Cover/most_,dh=high*Cover/most_; if(!dw) dw=1; if(!dh) dh=1;
    const unsigned left_=Whole-dw,top=Above+(Cover-dh)/2;
    // Each point is the mean of all that lies under it, the ones at its edges by their share; in 256ths
    for(unsigned y=0;y<dh;y++) for(unsigned x=0;x<dw;x++) {
        const unsigned x0=x*w*256/dw,x1=(x+1)*w*256/dw,y0=y*h*256/dh,y1=(y+1)*h*256/dh; float sum[3]={0,0,0},all=0;
        for(unsigned sy=y0>>8;sy*256<y1 && sy<h;sy++) for(unsigned sx=x0>>8;sx*256<x1 && sx<w;sx++) {
            const unsigned a=sx*256>x0 ? sx*256 : x0,b=(sx+1)*256<x1 ? (sx+1)*256 : x1,c=sy*256>y0 ? sy*256 : y0,d=(sy+1)*256<y1 ? (sy+1)*256 : y1; const float part_=(float)(int)(b-a)*(float)(int)(d-c);
            all+=part_; for(unsigned i=0;i<parts;i++) sum[i]+=part_*(float)mean[i][sy*part[i].v/tall*part[i].wide*2+sx*part[i].h/most];
        }
        int v[3]; for(unsigned i=0;i<3;i++) v[i]=all ? (int)(sum[i]/all) : 0;
        unsigned char *o=pixel+(top+y)*Line+1+(left_+x)*4; const int l=v[0]+128;
        o[0]=byte(l+(v[2]*359>>8)); o[1]=byte(l-((v[1]*88+v[2]*183)>>8)); o[2]=byte(l+(v[1]*454>>8)); o[3]=255;
    }
    return true;
}
// How many bytes of the PNG, always one. known: the cover is in it; else it is clear all over
static unsigned make(const unsigned char *p,unsigned n,unsigned char *to,bool &known) {
    memset(pixel,0,sizeof pixel);
    known=draw(p,n);
    static const unsigned char start[]={137,80,78,71,13,10,26,10}; memcpy(to,start,8); out=to+8;
    unsigned char *head=begin("IHDR"); four(Whole); four(Whole); *out++=8; *out++=6; *out++=0; *out++=0; *out++=0; finish(head);
    unsigned char *data=begin("IDAT"); *out++=0x78; *out++=1; held=many=0; put(1,1); put(1,2);
    const unsigned end_=sizeof pixel; unsigned a=1,b=0;
    for(unsigned i=0;i<end_;i++) { a+=pixel[i]; if(a>=65521) a-=65521; b+=a; if(b>=65521) b-=65521; }
    for(unsigned i=0;i<end_;) {
        unsigned run=0; while(run<259 && i+run<end_ && !pixel[i+run]) ++run;
        if(run>3) { letter(0); again(run-1); i+=run; } else letter(pixel[i++]);
    }
    letter(256); while(many) put(0,1);
    four(b<<16|a); finish(data); finish(begin("IEND"));
    return (unsigned)(out-to);
}
}

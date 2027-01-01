#pragma once
// Area averages for the 640 x 480 driver plane. The 3:2 geometry is documented
// by VoCao WH/V75 (V62); this implementation also handles the other CN sizes.
// Work on the Y and interleaved UV sample grids separately, rounding only once.
namespace cluster_scale {
using U=unsigned;
using Byte=unsigned char;
enum : U { Width=640, Height=480, MaxWidth=960 };

template<U Channels>
static inline U sample(const Byte *p) {
    // The two chroma channels fit in separate 16-bit lanes throughout the
    // fixed-ratio filter (the largest sum is 255 * 81).
    return Channels==1 ? p[0] : p[0]|((U)p[1]<<16);
}

template<U Weight>
static inline Byte fixedAverage(U sum) {
    // A rounded-up reciprocal is exact over [0, 255 * Weight]. Use one
    // 32-bit multiply and shift, including on the Cortex-A9 build.
    constexpr U unit=1u<<19,factor=(unit+Weight-1)/Weight;
    static_assert(255u*Weight*(factor*Weight-unit)<unit,"exact integer average");
    static_assert(factor<=0xffffffffu/(255u*Weight),"32-bit product");
    return (Byte)((sum*factor)>>19);
}

// (Group+1):Group, for 960, 800 and 720. In each group of source samples,
// adjacent output samples share the middle vertical sum. The horizontal
// coefficients and the final divisor are constants in the inner loop.
template<U Group,U Channels>
static void fixedRow(const Byte *p,U row,Byte *to) {
    static_assert(Width%(Group*Channels)==0,"complete sample groups");
    const U stride=Width+Width/Group,phase=row%Group;
    const Byte *a=p+(row+row/Group)*stride,*b=a+stride;
    U wa=Group-phase,wb=phase+1;
    if(Group==2) {
        // V62 alternates 2:1 and 1:2 vertically. Always put the double row first.
        if(phase) { const Byte *swap=a; a=b; b=swap; }
        wa=2; wb=1;
    }
    constexpr U weight=(Group+1)*(Group+1);
    for(U x=0;x<Width;x+=Group*Channels) {
        U left=sample<Channels>(a)*wa+sample<Channels>(b)*wb;
        #pragma clang loop unroll(full)
        for(U k=0;k<Group;k++) {
            const U offset=(k+1)*Channels;
            const U right=sample<Channels>(a+offset)*wa+sample<Channels>(b+offset)*wb;
            const U sum=left*(Group-k)+right*(k+1);
            if(Channels==1) *to++=fixedAverage<weight>(sum);
            else { *to++=fixedAverage<weight>(sum&65535u); *to++=fixedAverage<weight>(sum>>16); }
            left=right;
        }
        a+=(Group+1)*Channels; b+=(Group+1)*Channels;
    }
}

// Other 4:3 sizes that the phone may return. Their <= 3:2 ratio can span
// three input samples instead of the two in the fixed-ratio profiles.
struct Span { unsigned short first,a,b,c; };
static struct {
    U width,divisor,reciprocal;
    Span span[Width];
} plan;

static void prepare(U width) {
    if(plan.width==width) return;
    U gcd=width,rest=Width;
    while(rest) { const U next=gcd%rest; gcd=rest; rest=next; }
    const U in=width/gcd,out=Width/gcd;
    plan.divisor=in*in;
    plan.reciprocal=(1u<<24)/plan.divisor;
    U first=0,phase=0;
    for(U x=0;x<Width;x++) {
        const U a=out-phase;
        const U remaining=in-a,b=remaining<out ? remaining : out;
        plan.span[x]={(unsigned short)first,(unsigned short)a,(unsigned short)b,(unsigned short)(remaining-b)};
        ++first; phase+=in-out;
        if(phase>=out) { ++first; phase-=out; }
    }
    plan.width=width;
}

static inline Byte normalized(U sum) {
    // Valid widths are multiples of four, so the reduced numerator is <= 240.
    // The product fits 32 bits and the reciprocal is at most one quotient short.
    const U q=(sum*plan.reciprocal)>>24;
    return (Byte)(q+(sum-q*plan.divisor>=plan.divisor));
}

template<U Channels>
static void otherRow(const Byte *p,U width,U row,Byte *to) {
    prepare(width);
    const Span v=plan.span[row];
    const Byte *a=p+v.first*width,*b=a+width;
    static unsigned short vertical[MaxWidth];
    // The unnormalized vertical sum of adjacent bytes fits in two 16-bit lanes.
    // Keep their precision for the horizontal pass, as in the fixed-ratio path.
    if(v.c) {
        const Byte *c=b+width;
        for(U x=0;x<width;x+=2) {
            const U sum=sample<2>(a+x)*v.a+sample<2>(b+x)*v.b+sample<2>(c+x)*v.c;
            vertical[x]=(unsigned short)sum; vertical[x+1]=(unsigned short)(sum>>16);
        }
    } else {
        for(U x=0;x<width;x+=2) {
            const U sum=sample<2>(a+x)*v.a+sample<2>(b+x)*v.b;
            vertical[x]=(unsigned short)sum; vertical[x+1]=(unsigned short)(sum>>16);
        }
    }
    for(U x=0;x<Width/Channels;x++) {
        const Span s=plan.span[x];
        const unsigned short *at=vertical+s.first*Channels;
        for(U channel=0;channel<Channels;channel++) {
            U sum=at[channel]*s.a+at[channel+Channels]*s.b;
            if(s.c) sum+=at[channel+2*Channels]*s.c;
            *to++=normalized(sum);
        }
    }
}

// Called by the driver renderer with its validated 4:3 dimensions. The input
// is a packed plane with width bytes per row. For interleaved UV, r is a
// chroma row (half the luma height), and the output is 320 pairs.
template<U Channels>
static void row(const Byte *p,U width,U r,Byte *to) {
    static_assert(Channels==1 || Channels==2,"NV12 sample grid");
    switch(width) {
        case Width: for(U x=0;x<Width;x++) to[x]=p[r*Width+x]; break;
        case 720: fixedRow<8,Channels>(p,r,to); break;
        case 800: fixedRow<4,Channels>(p,r,to); break;
        case 960: fixedRow<2,Channels>(p,r,to); break;
        default: otherRow<Channels>(p,width,r,to); break;
    }
}
}

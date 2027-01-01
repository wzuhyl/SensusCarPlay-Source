#pragma once
// How large the HMI makes the part of an open tile where an app like ours gets the touches: in the upper 179 of its 576 lines a touch
// goes to the radio, which then closes the tile. The sizes come from a table of the HMI, one line for each way in which the tile is shown,
// in the same place as the table of choice.h. Here it is only read and written into the report; nothing in the HMI is changed.
namespace field {
enum : unsigned { Kind=0x421809c4, Look=3000, Tries=40, Most=24, Lines=24, Wide=512 };   // Kind: the other sort of table, read by the same code of the radio
static const char Name[]="HMICHART_QT_WIDGET_SIZE";
static unsigned lookAt,tries; static bool done;
static unsigned sizes[Lines][Most],columns,lines;         // as read
// A name of the HMI's, for the report
static const wchar_t *text(unsigned from,wchar_t (&to)[40]) {
    unsigned n=0,v=0;
    for(;from>=0x10000 && n<39;n++) {
        const unsigned at=from+n;
        if((!n || !(at&3)) && !choice::word(at&~3u,v)) break;
        const unsigned c=v>>(at&3)*8&255;
        if(c<32 || c>126) break;
        to[n]=(wchar_t)c;
    }
    to[n]=0;
    return to;
}
// The table of that name. tell: write down which others are there that have to do with Qt
static unsigned table(unsigned manager,bool tell) {
    unsigned cell=0,said=0; int i=0;
    if(!choice::word(manager+4,cell)) return 0;
    for(;i<1000 && cell;i++) {
        unsigned c[3],e[2]; wchar_t s[40];
        if(!fourth::get(cell,c,12) || !fourth::get(c[2],e,8)) return 0;
        if(choice::same(e[0],Name)) return e[1];
        if(tell && said<20) { text(e[0],s); for(unsigned k=0;s[k];k++) if(s[k]=='Q' && (s[k+1]|32)=='t') { ++said; ihu_log(L"[field] there is a table %s",s); break; } }
        cell=c[1];
    }
    if(tell) ihu_log(L"[field] no table of the sizes among %d",i);
    return 0;
}
static bool no(const wchar_t *what) { if(tries==Tries) ihu_log(L"[field] the sizes of the tile cannot be read: %s",what); return false; }
static bool read() {
    unsigned m=0,strings[2],unit=0,t[17],note[8]; static unsigned plan[Most/8+Most],line[Wide/4]; wchar_t s[40];
    if(!fourth::current() && !fourth::find()) return no(L"no HMI");
    if(!fourth::place(note)) { fourth::drop(); return no(L"not the HMI we know, or not ready"); }
    if(!choice::word(choice::Manager,m) || !m || !fourth::get(m+0x3c,strings,8) || !strings[0] || !choice::word(m+0x54,unit) || !unit || unit>16) return no(L"no manager");
    const unsigned db=table(m,tries==Tries);
    if(!db || !fourth::get(db,t,sizeof t)) return no(L"no such table");
    columns=t[0x14/4]; lines=t[0x18/4];
    const unsigned size=t[0x34/4],data=t[0xc/4],head=t[0x3c/4];
    if((t[0]!=Kind && t[0]!=choice::Kind) || !(t[0x38/4]&255) || !data || !columns || columns>Most || !lines || size<4 || size>Wide || size&3) {
        if(tries==Tries) ihu_log(L"[field] kind %x, %u columns, %u lines of %u bytes, filled %x",t[0],columns,lines,size,t[0x38/4]);
        return no(L"another sort of table");
    }
    const unsigned kinds=(columns-1)/8+1,names=unit==1 ? columns : (columns+1)/2;
    if(!fourth::get(head+12,plan,(kinds+names)*4)) return no(L"no plan");
    ihu_log(L"[field] the sizes of the tile: kind %x, %u columns, %u lines of %u bytes",t[0],columns,lines,size);
    if(lines>Lines) lines=Lines;
    unsigned off[Most],width[Most];
    for(unsigned i=0;i<columns;i++) {
        const unsigned id=unit==1 ? plan[kinds+i] : plan[kinds+i/2]>>(i&1 ? 0 : 16)&0xffff; unsigned kind=0;
        off[i]=choice::place(plan,i,kind); width[i]=kind==5 ? 1 : kind==4 ? 2 : 4;
        ihu_log(L"[field] column %u: %s, kind %u, at %u",i,text(strings[1]+unit*id,s),kind,off[i]);
    }
    for(unsigned l=0;l<lines;l++) {
        if(!fourth::get(data+l*size,line,size)) return no(L"it has gone");
        for(unsigned i=0;i<columns;i++) {
            const unsigned v=off[i]+width[i]<=size ? line[off[i]/4]>>(off[i]&3)*8&(width[i]==4 ? ~0u : (1u<<width[i]*8)-1) : 0;
            sizes[l][i]=v; ihu_log(L"[field] line %u, column %u: %d (%x)",l,i,(int)v,v);
        }
    }
    return true;
}
// One round of present.h, on its thread
static void step() {
    const unsigned t=GetTickCount();
    if(done || fourth::never || !quiet::readOf || (lookAt && (int)(t-lookAt)<(int)Look)) return;
    lookAt=t|1; ++tries;
    done=read() || tries>=Tries;
}
}

#pragma once
namespace hw {
// Draw inside the granted rectangle, with no crop or stretch of an old layout.
static Rect fit(Rect box,U shape,U progress=250) {
    const int w=shape==shared::Tile ? shared::Canvas : shared::MainWidth;
    const int h=shape==shared::Tile ? shared::TileHeight : shared::MainHeight;
    int x=box.w,y=box.h;
    if(x*h>y*w) x=(y*w+h/2)/h; else y=(x*h+w/2)/w;
    // Ease out over 250 ms, centred horizontally, moving up into place.
    const int left=progress>=250 ? 0 : 250-(int)progress;
    const int inset=left*left/625;
    x-=x*inset/1000; y-=y*inset/1000;
    return {box.x+(box.w-x)/2,box.y+(box.h-y)/2-box.h*inset/2400,x,y};
}
// Two texture pairs: the last frame in the old layout and the incoming
// picture. Either the radio or the phone may move first.
struct Animation {
    U area,begin,fade,wait,tag[2],front,old,progress;
    bool moving,blending,waiting;
    bool upload,hold,blend,again; // decisions for this draw
    void step(U target,U config,U incoming,bool ready,U will,U now) {
        if(area!=target) {
            moving=area && target;
            area=target; begin=now; blending=waiting=false;
        }
        const U elapsed=(int)(now-will)<0 ? 0 : now-will;
        const bool shrinking=area && will && elapsed<1500;
        // Freeze the old frame while the phone blurs and rearranges it.
        upload=ready && !(area && incoming && tag[front]==incoming &&
            (shrinking || ((incoming&3)!=area && now-begin<1500)));
        if(upload) {
            if(area && tag[front] && tag[front]!=incoming) front^=1;
            tag[front]=incoming;
        }
        hold=blend=again=false;
        if(!area || (!tag[0] && !tag[1])) return; // phone or decoder without usable stamps
        if(tag[front]!=config || (config&3)!=area) {
            if(!waiting) { waiting=true; wait=now; }
            if(now-wait<1500) hold=true;
            else moving=blending=false; // missing timestamp or VideoConfig
        } else {
            waiting=false;
            if(moving && !blending) { blending=true; fade=now; }
            if(blending && now-fade>=100) moving=blending=false;
        }
        // If the phone is ahead, keep the image of the still visible area.
        const U prior=front^1;
        const bool ahead=!moving && (tag[prior]&3)==area;
        old=hold && (tag[front]&3) && !ahead ? front : prior;
        blend=!hold && blending && (tag[old]&3) && (tag[old]&3)!=area;
        progress=shrinking ? (elapsed<250 ? 250-elapsed : 0) : now-begin;
        again=hold || blend || (shrinking && elapsed<250);
    }
};
}

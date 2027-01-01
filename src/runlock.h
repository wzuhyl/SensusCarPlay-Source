#pragma once
#include "appid.h"

namespace runlock {
enum Result { Ready, LocalBusy, OtherBusy, Failed };
struct Guard {
    HANDLE local=0, common=0;
    Guard()=default;
    Guard(const Guard&)=delete;
    Guard& operator=(const Guard&)=delete;
    ~Guard() { if(common) CloseHandle(common); if(local) CloseHandle(local); }

    static HANDLE take(const wchar_t *name,unsigned attempts,bool &busy) {
        for(unsigned i=0;i<attempts;i++) {
            SetLastError(0);
            HANDLE h=CreateMutexW(0,FALSE,name);
            busy=GetLastError()==183;                    // ERROR_ALREADY_EXISTS
            if(!h) return 0;
            if(!busy) return h;
            CloseHandle(h);
            if(i+1<attempts) Sleep(100);
        }
        return 0;
    }
    Result open(const wchar_t *own,const wchar_t *legacy=nullptr,unsigned attempts=1) {
        bool busy=false;
        local=take(own,attempts,busy);
        if(!local) return busy ? LocalBusy : Failed;
        if(!legacy) return Ready;
        common=take(legacy,attempts,busy);
        // Keep the local mutex until the caller has published any failure, so
        // another instance of this fork cannot have its status overwritten.
        return common ? Ready : busy ? OtherBusy : Failed;
    }
};
}

#pragma once

namespace worker {
// Closing a thread handle does not stop the thread. The caller keeps whatever
// resources and interlocks the worker needs until it is actually signalled.
static void join(HANDLE &thread,const wchar_t *name,void (*progress)(bool)=nullptr) {
    if(!thread) return;
    const unsigned began=GetTickCount();
    bool told=false;
    for(;;) {
        const DWORD result=WaitForSingleObject(thread,100);
        if(!result) break;
        const bool delayed=GetTickCount()-began>=3000;
        if(delayed && !told) { ihu_log(L"[worker] still waiting for %s to release its resources",name); told=true; }
        if(progress) progress(delayed);
        if(result!=258) Sleep(100);                     // WAIT_TIMEOUT, or an unexpected wait error
    }
    CloseHandle(thread);
    thread=0;
}
}

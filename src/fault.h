#pragma once
// For the handlers that put things right when the program crashes. They hear of every exception first, also of one that a library
// throws and catches itself: a C++ one, or a mere message. After those the program goes on.
// shortcut: an access violation that a library catches still counts as the end. To tell them apart takes the filter for unhandled ones.
namespace fault {
static bool fatal(void **p) {                             // p: EXCEPTION_POINTERS, the first is the record, which begins with the code
    if(!p || !p[0]) return true;
    const unsigned code=*(const unsigned*)p[0];
    return code>=0x80000000u && code!=0x80000001u && code!=0x80000003u &&
           code!=0x80000004u && code!=0xe06d7363u; // guard page, breakpoint, single-step, C++
}
}

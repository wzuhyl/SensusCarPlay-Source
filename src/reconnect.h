#pragma once

// Retrying an occupied receiver must not extend the original handover deadline.
struct PendingConnect {
    enum : unsigned { Most=4000 };
    unsigned since,due;
    bool pending,air;
    void request(unsigned now,bool wireless,unsigned delay) {
        if(!pending) since=now;
        pending=true; air=wireless; due=now+delay;
    }
    bool ready(unsigned now) const { return pending && (int)(now-due)>=0; }
    bool expired(unsigned now) const { return pending && now-since>=Most; }
    void clear() { pending=false; }
};

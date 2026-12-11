#ifndef VAAPI_HANDOFF_LOCK_H
#define VAAPI_HANDOFF_LOCK_H

#include <mutex>
#include <utility>

// Every camera shares one VAAPI device. The Intel driver drops its own lock
// while it waits for a frame to finish. Freeing a decoder context in that gap
// calls a method that is already gone and the process dies. Handing a frame
// to the window and freeing a decoder context both hold this lock for the
// whole call.

inline std::mutex &vaapiHandoffMutex()
{
    static std::mutex mutex;
    return mutex;
}

template <typename Fn>
void duringVaapiHandoff(Fn &&fn)
{
    std::lock_guard<std::mutex> lock(vaapiHandoffMutex());
    std::forward<Fn>(fn)();
}

template <typename Fn>
void duringVaapiContextFree(Fn &&fn)
{
    std::lock_guard<std::mutex> lock(vaapiHandoffMutex());
    std::forward<Fn>(fn)();
}

#endif

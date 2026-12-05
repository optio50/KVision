#include "qmlavthread.h"

void QmlAVWorkerThread::requestInterrupt()
{
    if (m_worker) {
        m_worker->requestInterrupt();
    }

    m_loopInterruptRequested.store(true, std::memory_order_release);
}

void QmlAVWorkerThread::run()
{
    assert(m_worker);

    while (!m_loopInterruptRequested.load(std::memory_order_acquire)) {
        QmlAVLoopController ctrl = m_worker->invoke();
        if (ctrl.isBreak()) {
            break;
        }

        std::this_thread::yield();
        // Sleep in short pieces so a stop request is noticed. One long sleep
        // keeps the window waiting until that sleep ends.
        for (int64_t left = ctrl.sleepUs();
             left > 0
             && !m_loopInterruptRequested.load(std::memory_order_acquire)
             && !m_skipSleep.load(std::memory_order_acquire);) {
            const int64_t step = left > 50000 ? int64_t(50000) : left;
            std::this_thread::sleep_for(std::chrono::microseconds(step));
            left -= step;
        }
        m_skipSleep.store(false, std::memory_order_release);
    }

    setRunning(false);
    m_waitCond.notify_all();
}

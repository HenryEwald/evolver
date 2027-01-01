#pragma once
#include <QByteArray>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace Fluid {
// FIX-508: one background thread that works for the newest request only. A request is named by a key made
// from everything the work reads. A result whose key is no longer wanted is dropped, never handed out.
// `work` runs on that thread, so it may use only what it captured by value. `arrived` runs there too, and
// only for a result that an earlier get() had to go without.
template<class T>
class LatestJob {
public:
    using Result = std::shared_ptr<const T>;
    explicit LatestJob(std::function<void()> arrived = {}) : arrived(std::move(arrived)) {}
    ~LatestJob()
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            quitting = true;
        }
        changed.notify_all();
        if (thread.joinable())
            thread.join();
    }
    LatestJob(const LatestJob &) = delete;
    LatestJob &operator=(const LatestJob &) = delete;

    Result find(const QByteArray &key) const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return done && doneKey == key ? done : Result();
    }
    // The result, or null while it is prepared. Only the call that starts the work waits for it, so many
    // refreshes of one design do not add up their waits.
    Result get(const QByteArray &key, std::function<T()> work, int waitMs)
    {
        std::unique_lock<std::mutex> lock(mutex);
        if (done && doneKey == key)
            return done;
        if (!active || wantedKey != key) {
            wantedKey = key;
            next = std::move(work);
            active = true;
            missed = false;
            if (!thread.joinable())
                thread = std::thread([this] { run(); });
            changed.notify_all();
            changed.wait_for(lock, std::chrono::milliseconds(waitMs), [&] { return !active; });
        }
        if (!active && done && doneKey == key)
            return done;
        missed = true;
        return {};
    }
    void wait(int ms)
    {
        std::unique_lock<std::mutex> lock(mutex);
        changed.wait_for(lock, std::chrono::milliseconds(ms), [&] { return !active; });
    }
    // The next get() works again, for a result that may differ for the same key.
    void forget()
    {
        std::lock_guard<std::mutex> lock(mutex);
        done.reset();
        doneKey.clear();
    }
    bool pending() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return active;
    }
    int dropped() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return droppedCount;
    }

private:
    void run()
    {
        std::unique_lock<std::mutex> lock(mutex);
        for (;;) {
            changed.wait(lock, [&] { return quitting || next; });
            if (quitting)
                return;
            auto work = std::move(next);
            next = nullptr;
            const QByteArray key = wantedKey;
            lock.unlock();
            Result result = std::make_shared<T>(work());
            work = nullptr;
            lock.lock();
            bool tell = false;
            if (key == wantedKey) {
                next = nullptr;
                done.swap(result);
                doneKey = key;
                active = false;
                tell = missed && !quitting;
            } else {
                ++droppedCount;
            }
            changed.notify_all();
            lock.unlock();
            result.reset(); // a fine study takes a while to free: not under the lock
            if (tell && arrived)
                arrived();
            lock.lock();
        }
    }
    mutable std::mutex mutex;
    std::condition_variable changed;
    std::function<void()> arrived;
    std::function<T()> next;
    QByteArray wantedKey, doneKey;
    Result done;
    bool active = false, missed = false, quitting = false;
    int droppedCount = 0;
    std::thread thread;
};
}

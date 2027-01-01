// FIX-508: the background job hands out the newest request only, and never a result for another key.
#include "unit.h"
#include "fluid/latestjob.h"
#include <atomic>
#include <future>
UNIT_SUITE(latestJob)
{
    std::atomic<int> arrivals{0}, runs{0};
    std::promise<void> gate, started;
    auto open = gate.get_future().share();
    const auto caller = std::this_thread::get_id();
    std::atomic<bool> sameThread{false};
    {
        Fluid::LatestJob<int> job([&] { ++arrivals; });
        auto work = [&](int value) { return [&, value] { ++runs; sameThread = sameThread || std::this_thread::get_id() == caller; return value; }; };
        const auto quick = job.get("quick", work(1), 30000);
        u.check(quick && *quick == 1 && arrivals == 0, "a quick result comes from the call itself, without a second notice");
        u.check(job.get("quick", work(9), 0) == quick && runs == 1, "a held result is not made again");

        u.check(!job.get("old", [&, open] { ++runs; started.set_value(); open.wait(); return 2; }, 0), "a slow result is not waited for");
        started.get_future().wait();
        u.check(job.pending() && !job.get("old", work(9), 30000), "a second request for it returns at once");
        u.check(!job.get("middle", work(3), 0) && !job.get("new", work(4), 0), "the request changes twice");
        gate.set_value();
        job.wait(30000);
        const auto newest = job.find("new");
        u.check(newest && *newest == 4, "the newest request is answered");
        u.check(!job.find("old") && !job.find("middle") && job.dropped() == 1 && runs == 3, "the old result is dropped and the middle one never made");
        job.forget();
        const auto again = job.get("new", work(5), 30000);
        u.check(again && *again == 5, "after forget() the work runs again");
    }
    u.check(arrivals == 1, QString("one notice for the one result that was missed: %1").arg(int(arrivals)));
    u.check(!sameThread, "no work ran on the calling thread");
}

#pragma once
#include "../fluid/limitsearch.h"

namespace Mcp {
// One sweep lane, one point at a time. Each continuation consumes its ticket
// before touching the worker, including synchronous replies and destruction during close().
class SweepAttempts {
public:
    struct Ticket { std::string id; unsigned long long sequence; };
    Fluid::Limit::AttemptLedger ledger;
    bool begin(int point) {
        if(active) return false;
        auto id=ledger.reserve(std::to_string(point));
        if(!id) return false;
        current.id=*id;
        active=true;
        publishing=false;
        return true;
    }
    Ticket ticket() const { return current; }
    bool holds(const Ticket &t) const { return t.sequence==current.sequence && t.id==current.id; }
    bool take(const Ticket &t) {
        if(!holds(t)) return false;
        ++current.sequence;
        return true;
    }
    bool claimPublication(const std::string &id) {
        if(!active || publishing || current.id!=id) return false;
        publishing=true;
        ++current.sequence;
        return true;
    }
    bool settle(bool stopped,bool failed,const std::string &detail,double seconds,bool retryable=false) {
        if(!active) return false;
        active=false;
        ++current.sequence;
        if(stopped) {
            ledger.cancel();
            ledger.chargeCancelled(current.id,seconds);
            return true;
        }
        const auto result=failed ? ledger.fail(current.id,detail,retryable,seconds)
                                 : ledger.complete(current.id,detail,seconds);
        return result==Fluid::Limit::Delivery::Accepted;
    }
private:
    Ticket current{};
    bool active=false,publishing=false;
};
}

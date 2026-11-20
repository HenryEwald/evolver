#pragma once
#include <QtGlobal>
namespace Authoring {
// Explicit deterministic input fixture for byte-for-byte emission tests.
// Normal authoring keeps QUuid allocation; this scope is never used by hosts.
class ScopedTestAuthorIds {
public:
    ScopedTestAuthorIds();
    ~ScopedTestAuthorIds();
    ScopedTestAuthorIds(const ScopedTestAuthorIds &)=delete;
    ScopedTestAuthorIds &operator=(const ScopedTestAuthorIds &)=delete;
private:
    quint64 next=0;
    quint64 *previous=nullptr;
};
}

#pragma once
#include "modeldocument.h"
#include <QUuid>
namespace Authoring {
// MR-2: a generated graph has identities derived from its immutable input.
// Manual authoring and explicit test fixtures keep their existing allocators.
class ScopedGeneratedAuthorIds {
public:
    explicit ScopedGeneratedAuthorIds(const QByteArray &input);
    ~ScopedGeneratedAuthorIds();
    ScopedGeneratedAuthorIds(const ScopedGeneratedAuthorIds &)=delete;
    ScopedGeneratedAuthorIds &operator=(const ScopedGeneratedAuthorIds &)=delete;
private:
    QUuid nameSpace;quint64 next=0;ScopedGeneratedAuthorIds *previous=nullptr;
    friend AuthorId newAuthorId();
};
}

#pragma once
#include "generator.h"
#include <optional>

namespace Fluid {
inline std::optional<FluidDesign> setSuppressed(const FluidDesign &source,const Id &id,bool value)
{
    if(id.isEmpty()) return {};
    FluidDesign next=source;
    bool found=false;
    for(auto &feature:next.features) if(feature.id==id) {
        if(found) return {};
        feature.suppressed=value;
        found=true;
    }
    if(!found) return {};
    return next;
}

// The panel always requests the ordinary open-wall study. A closed self-check
// cannot satisfy this request, even when the document hashes match.
struct StudyRequest {
    const FluidDesign document;
    const GenerateOptions options;
    const QString hash;
    explicit StudyRequest(const FluidDesign &source,GenerateOptions opts={})
        : document(source),options(opts),hash(document.sha256Hex()) {}

    GeneratedStudy run() const { return generate(document,options); }
    bool matches(const FluidDesign &live,GenerateOptions opts={}) const
    {
        return options.closeWettedFaces==opts.closeWettedFaces && hash==live.sha256Hex();
    }
};

inline bool prepareStudy(const FluidDesign &design,
                         std::optional<GeneratedStudy> &study,QString &hash)
{
    const StudyRequest request(design);
    if(study && study->errors.isEmpty() && hash==request.hash) return true;
    auto result=request.run();
    if(!request.matches(design)) return false;
    study=std::move(result);
    hash=request.hash;
    return true;
}
}

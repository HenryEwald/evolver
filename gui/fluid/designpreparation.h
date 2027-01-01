#pragma once
#include "datafilescene.h"
#include "designscene.h"
#include "generator.h"
#include "latestjob.h"

namespace Fluid {
// The mesh of a generated study as the Design view draws it, without its colour.
struct MeshPreview {
    QVector<std::array<float, 6>> lines, contactLines;
    QVector<DesignTriangle> triangles;
};
MeshPreview meshPreview(const GeneratedStudy &);

// Everything Design needs from one run of the generator.
struct PreparedDesign {
    GeneratedStudy study;
    GeneratedText text;
    MeshPreview mesh;
    QByteArray fileUserText, file;   // what composeDatafile() gives for this user text
    QStringList fileProblems;
};
PreparedDesign prepareDesign(const FluidDesign &);

// FIX-508: the two long steps of showing a design, each with its own thread.
struct DesignPreparation {
    explicit DesignPreparation(std::function<void()> studyArrived, std::function<void()> sceneArrived)
        : study(std::move(studyArrived)), scene(std::move(sceneArrived)) {}
    LatestJob<PreparedDesign> study;
    LatestJob<DatafileScene> scene;
    int waiting = 0;       // depth of Shell::waitForDesign()
    bool arrived = false;  // a study arrived during that wait
};
}

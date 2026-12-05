#include "theme.h"
#include "sectionpanel.h"
#include "../shell.h"
#include "historybar.h"
#include "../viewport.h"
#include <QButtonGroup>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>
#include <cmath>

namespace {
const int kSliderSteps = 1000;
}

SectionPanel::SectionPanel(QWidget *viewportCentre, Shell *owner)
    : QFrame(viewportCentre), shell(owner)
{
    setObjectName("designSectionPanel");
    setFrameShape(QFrame::StyledPanel);
    setAutoFillBackground(true);
    setMaximumWidth(300);
    auto layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetNoConstraint);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(6);
    auto heading = new QHBoxLayout;
    auto title = new QLabel("Section (view only)", this);
    title->setObjectName("designSectionTitle");
    auto font = title->font();
    font.setBold(true);
    title->setFont(font);
    heading->addWidget(title, 1);
    auto done = new QPushButton("Done", this);
    done->setObjectName("designSectionDone");
    Theme::setRole(done, "command", "check");
    heading->addWidget(done);
    layout->addLayout(heading);
    auto axisRow = new QHBoxLayout;
    axes = new QButtonGroup(this);
    axes->setExclusive(true);
    const char *names[] = {"X", "Y", "Z"};
    for (int i = 0; i < 3; ++i) {
        auto button = new QPushButton(names[i], this);
        button->setObjectName(QString("designSectionAxis%1").arg(names[i]));
        button->setCheckable(true);
        Theme::setRole(button, "segment");
        axes->addButton(button, i);
        axisRow->addWidget(button);
    }
    flip = new QPushButton("Flip", this);
    flip->setObjectName("designSectionFlip");
    flip->setCheckable(true);
    flip->setToolTip("Discard the other side of the plane");
    Theme::setRole(flip, "command", "refresh-cw");
    axisRow->addWidget(flip);
    layout->addLayout(axisRow);
    auto offsetRow = new QHBoxLayout;
    slider = new QSlider(Qt::Horizontal, this);
    slider->setObjectName("designSectionSlider");
    slider->setRange(0, kSliderSteps);
    offsetRow->addWidget(slider, 1);
    value = new QDoubleSpinBox(this);
    value->setObjectName("designSectionValue");
    value->setDecimals(6);
    value->setKeyboardTracking(false);
    value->setRange(-1e9, 1e9);
    offsetRow->addWidget(value);
    layout->addLayout(offsetRow);
    connect(done, &QPushButton::clicked, this, [this] { close(); });
    connect(axes, &QButtonGroup::idClicked, this, [this](int axis) { chooseAxis(axis); });
    connect(flip, &QPushButton::clicked, this, [this](bool checked) {
        auto next = section();
        next.flipped = checked;
        apply(next);
    });
    connect(slider, &QSlider::valueChanged, this, [this](int step) {
        if (updating)
            return;
        const auto &scene = shell->viewport->designScene();
        const auto span = Fluid::planeTravel(section().axis, scene.low, scene.high);
        setOffset(span.low + (span.high - span.low) * step / kSliderSteps);
    });
    connect(value, &QDoubleSpinBox::valueChanged, this, [this](double offset) {
        if (!updating)
            setOffset(offset);
    });
    owner->viewportCentre->installEventFilter(this);
    hide();
}

const Fluid::DesignSection &SectionPanel::section() const
{
    return shell->viewport->designSectionState();
}

void SectionPanel::open()
{
    const auto &scene = shell->viewport->designScene();
    auto next = Fluid::centredSection(section().axis, scene.low, scene.high);
    next.flipped = section().flipped;
    shell->viewport->designSceneChanged = [this] { syncRange(); };
    apply(next);
    show();
    raise();
    reposition();
}

void SectionPanel::close()
{
    auto next = section();
    next.on = false;
    shell->viewport->setDesignSection(next);
    shell->viewport->designSceneChanged = nullptr;
    hide();
    shell->layoutDesignOverlays();
}

void SectionPanel::chooseAxis(int axis)
{
    const auto &scene = shell->viewport->designScene();
    auto next = Fluid::centredSection(axis, scene.low, scene.high);
    next.flipped = section().flipped;
    apply(next);
}

void SectionPanel::setOffset(double offset)
{
    const auto &scene = shell->viewport->designScene();
    auto next = section();
    next.offset = Fluid::clampOffset(offset, Fluid::planeTravel(next.axis, scene.low, scene.high));
    apply(next);
}

void SectionPanel::apply(const Fluid::DesignSection &next)
{
    shell->viewport->setDesignSection(next);
    refreshControls();
}

void SectionPanel::syncRange()
{
    if (!isVisible())
        return;
    const auto &scene = shell->viewport->designScene();
    auto next = section();
    next.offset = Fluid::clampOffset(next.offset, Fluid::planeTravel(next.axis, scene.low, scene.high));
    apply(next);
}

void SectionPanel::refreshControls()
{
    const auto &scene = shell->viewport->designScene();
    const auto &current = section();
    const auto span = Fluid::planeTravel(current.axis, scene.low, scene.high);
    updating = true;
    if (auto button = axes->button(current.axis))
        button->setChecked(true);
    flip->setChecked(current.flipped);
    value->setValue(current.offset);
    const double fraction = span.high > span.low ? (current.offset - span.low) / (span.high - span.low) : 0.5;
    slider->setValue(int(std::lround(fraction * kSliderSteps)));
    updating = false;
}

bool SectionPanel::eventFilter(QObject *object, QEvent *event)
{
    if (object == shell->viewportCentre && event->type() == QEvent::Resize && isVisible())
        reposition();
    return QFrame::eventFilter(object, event);
}

// Bottom left of the viewport, above the History bar and clear of the centred bottom HUD.
void SectionPanel::reposition()
{
    shell->layoutDesignOverlays();
}

// INSPECT Section: shows or hides the local section plane over the Design scene.
void Shell::toggleDesignSection()
{
    if (!designSectionPanel)
        designSectionPanel = new SectionPanel(viewportCentre, this);
    if (designSectionPanel->isVisible())
        designSectionPanel->close();
    else
        designSectionPanel->open();
}

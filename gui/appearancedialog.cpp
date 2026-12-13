// gui/appearancedialog.cpp
#include "appearancedialog.h"
#include "motion.h"
#include "motionstyle.h"
#include "settings/settingsstore.h"
#include "theme.h"
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QTimer>
#include <QVBoxLayout>

namespace {
// Two slots and a pill that moves between them with the chosen mode's
// Standard duration and curve: a slide in Full, a fade in Reduced, a jump in
// Off. It runs only while the dialog is open.
class MotionSwatch : public QWidget {
public:
    explicit MotionSwatch(QWidget *parent) : QWidget(parent)
    {
        setObjectName("interfaceMotionPreview");
        setAccessibleName("Interface motion preview");
        setFixedSize(180, 36);
        tick.setInterval(1400);
        connect(&tick, &QTimer::timeout, this, [this] { step(); });
        tick.start();
    }
    void setPreviewMode(Motion::Mode m) { previewMode = m; step(); }
    Motion::Mode previewMode = Motion::Mode::Full;
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto t = Theme::tokens(Theme::current());
        const QRectF slot0(4, 6, 80, 24), slot1(96, 6, 80, 24);
        p.setPen(QPen(t.border, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(slot0, 6, 6);
        p.drawRoundedRect(slot1, 6, 6);
        QColor fill = t.accent;
        fill.setAlphaF(alpha);
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawRoundedRect(slot0.translated((slot1.left() - slot0.left()) * x, 0), 6, 6);
    }
private:
    void step()
    {
        on = !on;
        const double to = on ? 1 : 0;
        const int move = Motion::durationFor(previewMode, Motion::Standard, true, Motion::scale());
        const int fade = Motion::durationFor(previewMode, Motion::Standard, false, Motion::scale());
        QPointer<MotionSwatch> self(this);
        if (move > 0) {
            Motion::animate(this, "x", x, to, move, Motion::inOut(), [self](const QVariant &v) { if (self) { self->x = v.toDouble(); self->update(); } });
        } else {
            Motion::animate(this, "x", x, to, 0, Motion::inOut(), [self](const QVariant &v) { if (self) { self->x = v.toDouble(); self->update(); } });
            Motion::animate(this, "alpha", 0.25, 1.0, fade, Motion::out(), [self](const QVariant &v) { if (self) { self->alpha = v.toDouble(); self->update(); } });
        }
    }
    QTimer tick;
    double x = 0, alpha = 1;
    bool on = false;
};
} // namespace

bool editAppearance(QWidget *parent, SettingsStore *store)
{
    QDialog dialog(parent);
    dialog.setObjectName("appearancePreferences");
    dialog.setWindowTitle("Appearance");
    auto layout = new QVBoxLayout(&dialog);
    auto form = new QFormLayout;
    auto combo = new QComboBox(&dialog);
    combo->setObjectName("interfaceMotion");
    const auto platform = Motion::platformDefault();
    combo->addItem(QString("System default (%1)").arg(Motion::modeLabel(platform)), "system");
    combo->addItem("Full", "full");
    combo->addItem("Reduced", "reduced");
    combo->addItem("Off", "off");
    combo->setAccessibleName("Interface motion");
    combo->setToolTip("Full: slides and fades. Reduced: short fades only, no movement or loops. Off: instant.");
    // A verification run shows the running mode until its store holds a choice.
    QString saved = Motion::verificationLocked() ? Motion::settingName(Motion::mode()) : Motion::savedPreference();
    if (store && (!Motion::verificationLocked() || store->isModified("appearance/motion")))
        saved = store->value("appearance/motion").toString();
    combo->setCurrentIndex(qMax(0, combo->findData(saved)));
    form->addRow("Interface &motion", combo);
    auto swatch = new MotionSwatch(&dialog);
    form->addRow("Preview", swatch);
    layout->addLayout(form);
    auto note = new QLabel("Values from the engine never animate; they change at once and then flash.", &dialog);
    note->setWordWrap(true);
    note->setProperty("mutedText", true);
    layout->addWidget(note);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    const auto chosen = [combo, platform] { return Motion::resolve(combo->currentData().toString(), platform); };
    swatch->setPreviewMode(chosen());
    QObject::connect(combo, &QComboBox::currentIndexChanged, swatch, [swatch, chosen] { swatch->setPreviewMode(chosen()); });
    if (dialog.exec() != QDialog::Accepted) return false;
    const QString setting = combo->currentData().toString();
    if (store) {
        // Shell::applySetting applies a change; set the mode here too, since
        // choosing the stored value again emits nothing.
        store->setValue("appearance/motion", setting, "page");
        Motion::setMode(chosen());
    } else if (Motion::verificationLocked()) {
        Motion::setMode(chosen());
    } else {
        Motion::savePreference(setting);
        Motion::applyPreference();
    }
    MotionStyle::modeChanged();
    return true;
}

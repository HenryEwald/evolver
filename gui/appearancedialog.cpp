// gui/appearancedialog.cpp
#include "appearancedialog.h"
#include "motion.h"
#include "motionstyle.h"
#include "settings/previews.h"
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

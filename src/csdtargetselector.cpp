#include "csdtargetselector.h"

#include "csdtr.h"

#include <projectexplorer/buildconfiguration.h>
#include <projectexplorer/devicesupport/devicekitaspects.h>
#include <projectexplorer/devicesupport/devicemanager.h>
#include <projectexplorer/devicesupport/idevice.h>
#include <projectexplorer/project.h>
#include <projectexplorer/projectmanager.h>
#include <projectexplorer/runconfiguration.h>
#include <projectexplorer/target.h>
#include <utils/theme/theme.h>

#include <QBoxLayout>
#include <QFont>
#include <QFontMetrics>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPropertyAnimation>
#include <QPushButton>

namespace CSD {

using namespace ProjectExplorer;

namespace {
// The button's maximum width; elided a bit earlier to leave room for the indicator.
constexpr int kButtonMaxWidth = 280;
constexpr int kElideWidth = kButtonMaxWidth - 12;
constexpr int kIndicatorSize = 12;
} // namespace

TargetSelector::TargetSelector(QWidget *parent) : QWidget(parent) {
    this->setObjectName("TargetSelector");

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    // The target name; clicking opens the target menu.
    this->m_button = new QPushButton(this);
    this->m_button->setObjectName("TargetSelectorButton");
    this->m_button->setFlat(true);
    this->m_button->setFocusPolicy(Qt::NoFocus);
    this->m_button->setMaximumWidth(kButtonMaxWidth);
    QFont buttonFont = this->m_button->font();
    buttonFont.setBold(true);
    this->m_button->setFont(buttonFont);
    // The button fills the full height so the hover highlight spans the bar.
    this->m_button->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Expanding);
    layout->addWidget(this->m_button);

    // The device connection status circle (green / yellow / red).
    this->m_deviceIndicator = new QLabel(this);
    this->m_deviceIndicator->setObjectName("TargetSelectorDeviceIndicator");
    this->m_deviceIndicator->setFixedSize(kIndicatorSize, kIndicatorSize);
    this->m_deviceIndicator->setScaledContents(true);
    this->m_deviceIndicator->hide();
    this->m_deviceIndicator->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(this->m_deviceIndicator, 0, Qt::AlignVCenter);

    connect(this->m_button,
            &QPushButton::clicked,
            this,
            &TargetSelector::showTargetMenu);

    // Track hover over the whole widget; the filter also watches the child button,
    // otherwise leaving the widget through it would stick the highlight on.
    this->setAttribute(Qt::WA_Hover, true);
    this->installEventFilter(this);
    this->m_button->installEventFilter(this);

    // Follow the startup project and its targets.
    auto *projectManager = ProjectManager::instance();
    connect(projectManager,
            &ProjectManager::startupProjectChanged,
            this,
            &TargetSelector::refresh);
    connect(projectManager,
            &ProjectManager::projectAdded,
            this,
            &TargetSelector::refresh);
    connect(projectManager,
            &ProjectManager::projectRemoved,
            this,
            &TargetSelector::refresh);

    // Follow device state changes (the indicator colors depend on them).
    connect(DeviceManager::instance(),
            &DeviceManager::deviceUpdated,
            this,
            [this](Utils::Id id) {
                // Only react when the device we show the state of changed.
                if (!this->m_deviceId.isValid() || id == this->m_deviceId)
                    this->updateDeviceIndicator();
            });

    this->updateColors(Utils::creatorColor(Utils::Theme::Token_Text_Muted),
                       QColor(0, 0, 0, 14));
    this->refresh();
}

void TargetSelector::updateColors(const QColor &textColor,
                                  const QColor &hoverColor) {
    // The hover color carries the full alpha; the fader scales it 0..1.
    this->m_hoverColor = hoverColor;
    this->m_button->setStyleSheet(QStringLiteral(
        "QPushButton {"
        "  color: %1;"
        "  background: transparent;"
        "  border: none;"
        "  padding: 0;"
        "}")
        .arg(textColor.name(QColor::HexArgb)));
    this->update();
}

void TargetSelector::setFader(double value)
{
    this->m_fader = value;
    this->update();
}

bool TargetSelector::eventFilter(QObject *watched, QEvent *event) {
    switch (event->type()) {
    case QEvent::Enter:
    case QEvent::Leave: {
        // Recompute from underMouse(): the mouse may be over the child button.
        const bool hovered = this->underMouse();
        if (hovered != this->m_hovered) {
            this->m_hovered = hovered;
            // Stop a running fade first, or two animations fight over "fader".
            if (this->m_faderAnimation)
                this->m_faderAnimation->stop();
            auto *animation = new QPropertyAnimation(this, "fader");
            this->m_faderAnimation = animation;
            animation->setDuration(125);
            animation->setEndValue(hovered ? 1.0 : 0.0);
            animation->start(QAbstractAnimation::DeleteWhenStopped);
        }
        break;
    }
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
        this->m_hovered = this->underMouse();
        this->update();
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

void TargetSelector::paintEvent(QPaintEvent *event) {
    if (this->m_fader > 0.0) {
        QColor color = this->m_hoverColor;
        color.setAlphaF(color.alphaF() * this->m_fader);
        QPainter painter(this);
        painter.fillRect(this->rect(), color);
    }
    QWidget::paintEvent(event);
}

void TargetSelector::refresh() {
    Project *project = ProjectManager::startupProject();

    if (this->m_project != project) {
        if (this->m_project)
            this->m_project->disconnect(this);
        this->m_project = project;
        if (this->m_project) {
            connect(this->m_project,
                    &Project::activeTargetChanged,
                    this,
                    &TargetSelector::refresh);
            connect(this->m_project,
                    &Project::addedTarget,
                    this,
                    &TargetSelector::refresh);
            connect(this->m_project,
                    &Project::removedTarget,
                    this,
                    &TargetSelector::refresh);
            connect(this->m_project,
                    &Project::displayNameChanged,
                    this,
                    &TargetSelector::refresh);
        }
    }

    Target *target = project ? project->activeTarget() : nullptr;

    QString text;
    QString toolTip;
    if (target) {
        text = target->displayName();
        toolTip = target->overlayIconToolTip();
        if (toolTip.isEmpty())
            toolTip = Tr::tr("Kit: %1").arg(text);
    } else if (project) {
        text = Tr::tr("No target");
        toolTip = Tr::tr("The project has no configured target.");
    } else {
        text = Tr::tr("No project");
        toolTip = Tr::tr("Open a project to select a target.");
    }

    // Elide long target names to keep the title bar compact.
    const QFontMetrics fm(this->m_button->font());
    this->m_button->setText(fm.elidedText(text, Qt::ElideRight, kElideWidth));
    this->m_button->setToolTip(toolTip);

    this->updateDeviceIndicator();
}

void TargetSelector::updateDeviceIndicator() {
    // Device status indicator: the run device of the active target's kit.
    IDevice::ConstPtr device;
    if (Target *target = this->m_project ? this->m_project->activeTarget()
                                         : nullptr) {
        device = RunDeviceKitAspect::device(target->kit());
    }
    if (device) {
        this->m_deviceId = device->id();
        const QPixmap pixmap = device->deviceStateIcon();
        if (pixmap.isNull()) {
            // Unknown state: no icon to show.
            this->m_deviceIndicator->clear();
            this->m_deviceIndicator->hide();
        } else {
            this->m_deviceIndicator->setPixmap(pixmap);
            this->m_deviceIndicator->show();
        }
        this->m_deviceIndicator->setToolTip(device->deviceStateToString());
    } else {
        this->m_deviceId = Utils::Id{};
        this->m_deviceIndicator->clear();
        this->m_deviceIndicator->setToolTip(QString());
        this->m_deviceIndicator->hide();
    }
}

void TargetSelector::showTargetMenu() {
    if (!this->m_project)
        return;

    QMenu menu(this);
    Target *activeTarget = this->m_project->activeTarget();

    // First layer: the targets (kits) of the project.
    menu.addSection(Tr::tr("Target"));
    for (Target *target : this->m_project->targets()) {
        QAction *action = menu.addAction(target->displayName());
        action->setCheckable(true);
        action->setChecked(target == activeTarget);
        action->setIcon(target->targetSelectorIcon());
        connect(action,
                &QAction::triggered,
                this,
                [this, target] {
                    this->m_project->setActiveTarget(target,
                                                     SetActive::Cascade);
                });
    }
    if (this->m_project->targets().isEmpty()) {
        QAction *none = menu.addAction(Tr::tr("No targets"));
        none->setEnabled(false);
    }

    // Second layer: the build configurations of the active target.
    if (activeTarget) {
        menu.addSeparator();
        menu.addSection(Tr::tr("Build configuration"));
        BuildConfiguration *activeBc
            = activeTarget->activeBuildConfiguration();
        for (BuildConfiguration *bc : activeTarget->buildConfigurations()) {
            QAction *action = menu.addAction(bc->expandedDisplayName());
            action->setCheckable(true);
            action->setChecked(bc == activeBc);
            connect(action,
                    &QAction::triggered,
                    this,
                    [activeTarget, bc] {
                        activeTarget->setActiveBuildConfiguration(
                            bc, SetActive::Cascade);
                    });
        }

        // Third layer: the run configurations of the active build config.
        if (activeBc) {
            menu.addSeparator();
            menu.addSection(Tr::tr("Run configuration"));
            RunConfiguration *activeRc
                = activeTarget->activeRunConfiguration();
            for (RunConfiguration *rc : activeBc->runConfigurations()) {
                QAction *action = menu.addAction(rc->expandedDisplayName());
                action->setCheckable(true);
                action->setChecked(rc == activeRc);
                connect(action,
                        &QAction::triggered,
                        this,
                        [activeBc, rc] {
                            activeBc->setActiveRunConfiguration(rc);
                        });
            }
        }
    }

    menu.exec(this->m_button->mapToGlobal(
        QPoint(0, this->m_button->height())));
}

} // namespace CSD
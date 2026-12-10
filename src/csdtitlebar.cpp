#include "csdtitlebar.h"

#include "csdsettings.h"
#include "csdtargetselector.h"
#include "csdtitlebarbutton.h"
#include "csdtr.h"

#include <coreplugin/actionmanager/actionmanager.h>
#include <coreplugin/coreconstants.h>
#include <coreplugin/designmode.h>
#include <coreplugin/modemanager.h>
#include <debugger/debuggerconstants.h>
#include <help/helpconstants.h>
#include <projectexplorer/buildmanager.h>
#include <projectexplorer/project.h>
#include <projectexplorer/projectexplorer.h>
#include <projectexplorer/projectexplorerconstants.h>
#include <projectexplorer/projectexplorericons.h>
#include <projectexplorer/projectmanager.h>
#include <utils/stylehelper.h>
#include <utils/theme/theme.h>

#ifdef _WIN32
#include "qtwinbackports.h"

#include <Windows.h>
#include <dwmapi.h>
#endif

#include <QGuiApplication>
#include <QStyleHints>
#include <QBoxLayout>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QLabel>
#include <QMainWindow>
#include <QMenuBar>
#include <QPainter>
#include <QStyleOption>
#include <QTimer>

#if !defined(_WIN32)
#include <QMouseEvent>
#include <QWindow>
#endif

namespace CSD {

static QIcon tintedIcon(const QIcon &icon, const QColor &color) {
    QIcon result;
    for (const QIcon::Mode mode :
         {QIcon::Normal, QIcon::Active, QIcon::Disabled}) {
        QPixmap pixmap = icon.pixmap(QSize(64, 64), mode);
        if (pixmap.isNull())
            continue;
        QColor tintColor = color;
        if (mode == QIcon::Disabled)
            tintColor.setAlphaF(tintColor.alphaF() * 0.45);
        // Treat the icon as a grayscale mask: luminance becomes alpha and the
        // glyph is filled with tintColor (works for full-color images too).
        const QImage source = pixmap.toImage().convertToFormat(QImage::Format_ARGB32);
        QImage tinted = source;
        tinted.fill(Qt::transparent);
        {
            QPainter painter(&tinted);
            painter.setCompositionMode(QPainter::CompositionMode_Source);
            const QRgb *srcBits = reinterpret_cast<const QRgb *>(source.constBits());
            QRgb *dstBits = reinterpret_cast<QRgb *>(tinted.bits());
            const int tint = tintColor.rgb() & 0x00ffffff;
            const int tintAlpha = tintColor.alpha();
            for (int y = 0; y < source.height(); ++y) {
                for (int x = 0; x < source.width(); ++x) {
                    const QRgb pixel = *srcBits++;
                    const int alpha = qRed(pixel) + qGreen(pixel) + qBlue(pixel);
                    // luminance in 0..765 -> alpha in 0..255
                    const int pixelAlpha = (tintAlpha * alpha) / (3 * 255);
                    *dstBits++ = (pixelAlpha << 24) | tint;
                }
            }
        }
        tinted.setDevicePixelRatio(pixmap.devicePixelRatio());
        result.addPixmap(QPixmap::fromImage(tinted), mode);
    }
    return result;
}

TitleBar::TitleBar(CaptionButtonStyle captionButtonStyle,
                   TitleBarColorMode colorMode,
                   const QIcon &captionIcon,
                   QWidget *parent)
    : QWidget(parent),
      m_colorMode(colorMode),
      m_captionButtonStyle(captionButtonStyle) {
    this->setObjectName("TitleBar");
    this->setMinimumSize(QSize(0, 30));
    this->setMaximumSize(QSize(QWIDGETSIZE_MAX, 30));

    this->m_horizontalLayout = new QHBoxLayout(this);
    this->m_horizontalLayout->setSpacing(0);
    this->m_horizontalLayout->setObjectName("HorizontalLayout");
    this->m_horizontalLayout->setContentsMargins(0, 0, 0, 0);

    this->m_leftMargin = new QWidget(this);
    this->m_leftMargin->setObjectName("LeftMargin");
    this->m_leftMargin->setMinimumSize(QSize(5, 0));
    this->m_leftMargin->setMaximumSize(QSize(5, QWIDGETSIZE_MAX));
    this->m_horizontalLayout->addWidget(this->m_leftMargin);

    this->m_buttonCaptionIcon =
        new TitleBarButton(TitleBarButton::CaptionIcon, this);
    this->m_buttonCaptionIcon->setObjectName("ButtonCaptionIcon");
    this->m_buttonCaptionIcon->setMinimumSize(QSize(30, 30));
    this->m_buttonCaptionIcon->setMaximumSize(QSize(30, 30));
    this->m_buttonCaptionIcon->setFocusPolicy(Qt::NoFocus);
#ifdef _WIN32
    int icon_size = ::GetSystemMetrics(SM_CXSMICON);
#else
    int icon_size = 16;
#endif
    this->m_buttonCaptionIcon->setIconSize(QSize(icon_size, icon_size));
    const auto icon = [&captionIcon, this]() -> QIcon {
        if (!captionIcon.isNull()) {
            return captionIcon;
        }
        auto globalWindowIcon = this->window()->windowIcon();
        if (!globalWindowIcon.isNull()) {
            return globalWindowIcon;
        }
        globalWindowIcon = QGuiApplication::windowIcon();
        if (!globalWindowIcon.isNull()) {
            return globalWindowIcon;
        }
#ifdef _WIN32
        // Use system default application icon which doesn't need margin
        this->m_horizontalLayout->takeAt(
            this->m_horizontalLayout->indexOf(this->m_leftMargin));
        this->m_leftMargin->setParent(nullptr);
        HICON winIcon = ::LoadIconW(nullptr, IDI_APPLICATION);
        globalWindowIcon.addPixmap(
            QtWinBackports::qt_pixmapFromWinHICON(winIcon));
#else
#if !defined(__APPLE__)
        if (globalWindowIcon.isNull()) {
            globalWindowIcon = QIcon::fromTheme("application-x-executable");
        }
#endif
#endif
        return globalWindowIcon;
    }();
    // The caption icon keeps its original colors; only the monochrome
    // tool/mode icons are re-tinted to match the bar.
    this->m_buttonCaptionIcon->setIcon(icon);
    this->m_horizontalLayout->addWidget(this->m_buttonCaptionIcon);

    auto *mainWindow = qobject_cast<QMainWindow *>(this->window());
#if !defined(__APPLE__)
    if (mainWindow != nullptr) {
        this->m_menuBar = mainWindow->menuBar();
        this->m_horizontalLayout->addWidget(this->m_menuBar);
        this->m_menuBar->setFixedHeight(30);
    }
#endif

    // The window title, shown after the caption icon; left-aligned by default
    // or centered, and mouse-transparent so title bar dragging still works.
    this->m_titleLabel = new QLabel(this);
    this->m_titleLabel->setObjectName("TitleLabel");
    this->m_titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    this->m_titleLabel->setTextInteractionFlags(Qt::NoTextInteraction);
    // Native macOS window titles are bold.
    QFont titleFont = this->m_titleLabel->font();
    titleFont.setBold(true);
    this->m_titleLabel->setFont(titleFont);
    this->m_titleLabel->setSizePolicy(QSizePolicy::Expanding,
                                      QSizePolicy::Preferred);
    this->m_titleLabel->setMinimumWidth(0);
    this->m_titleLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    this->m_horizontalLayout->addWidget(this->m_titleLabel, 1, Qt::AlignBottom);
    this->m_titleLabel->installEventFilter(this);
    this->updateWindowTitle();

    // The current target (kit) selector.
    this->m_targetSelector = new TargetSelector(this);
    this->m_horizontalLayout->addWidget(this->m_targetSelector, 0, Qt::AlignBottom);

    // Spacing between the target selector and the run button; hidden with it.
    auto *targetSelectorSpacing = new QWidget(this);
    targetSelectorSpacing->setFixedWidth(8);
    this->m_targetSelectorSpacing = targetSelectorSpacing;
    this->m_horizontalLayout->addWidget(targetSelectorSpacing);

    Core::Command *commandRun =
        Core::ActionManager::command("ProjectExplorer.Run");

    auto onModeBarRunActionChanged = [commandRun, this] {
        this->m_buttonRun->setEnabled(commandRun->action()->isEnabled());
        this->m_buttonRun->disconnect(SIGNAL(clicked()));
        QObject::connect(this->m_buttonRun,
                         &QPushButton::clicked,
                         commandRun->action(),
                         &QAction::trigger);
    };

    this->m_buttonRun = new TitleBarButton(TitleBarButton::Tool, this);
    this->m_buttonRun->setMinimumSize(QSize(30, 30));
    this->m_buttonRun->setMaximumSize(QSize(30, 30));
    this->m_buttonRun->setIconSize(QSize(16, 16));
    this->m_buttonRun->setToolTip(Tr::tr("Run"));
    this->setBarIcon(this->m_buttonRun, QIcon(":/resources/lucide/play.svg"));
    QObject::connect(commandRun->action(),
                     &QAction::changed,
                     this->m_buttonRun,
                     onModeBarRunActionChanged);
    onModeBarRunActionChanged();
    this->m_horizontalLayout->addWidget(m_buttonRun);

    Core::Command *commandDebug =
        Core::ActionManager::command("Debugger.Debug");

    auto onModeBarDebugActionChanged = [commandDebug, this] {
        this->m_buttonDebug->setEnabled(commandDebug->action()->isEnabled());
        this->m_buttonDebug->disconnect(SIGNAL(clicked()));
        QObject::connect(this->m_buttonDebug,
                         &QPushButton::clicked,
                         commandDebug->action(),
                         &QAction::trigger);
    };

    this->m_buttonDebug = new TitleBarButton(TitleBarButton::Tool, this);
    this->m_buttonDebug->setMinimumSize(QSize(30, 30));
    this->m_buttonDebug->setMaximumSize(QSize(30, 30));
    this->m_buttonDebug->setIconSize(QSize(16, 16));
    this->m_buttonDebug->setToolTip(Tr::tr("Debug"));
    this->setBarIcon(this->m_buttonDebug, QIcon(":/resources/lucide/bug.svg"));
    QObject::connect(commandDebug->action(),
                     &QAction::changed,
                     this->m_buttonDebug,
                     onModeBarDebugActionChanged);
    onModeBarDebugActionChanged();
    this->m_horizontalLayout->addWidget(m_buttonDebug);

    Core::Command *commandBuild =
        Core::ActionManager::command(ProjectExplorer::Constants::BUILD);
    Core::Command *commandCancelBuild =
        Core::ActionManager::command("ProjectExplorer.CancelBuild");

    auto onModeBarBuildActionChanged =
        [commandBuild, commandCancelBuild, this] {
            if (ProjectExplorer::BuildManager::isBuilding(
                    ProjectExplorer::ProjectManager::startupProject())) {
                this->m_buttonBuild->setEnabled(
                    commandCancelBuild->action()->isEnabled());
                this->setBarIcon(this->m_buttonBuild,
                                 QIcon(":/resources/lucide/circle-stop.svg"));
                this->m_buttonBuild->setToolTip(Tr::tr("Cancel Build"));
                this->m_buttonBuild->disconnect(SIGNAL(clicked()));
                QObject::connect(this->m_buttonBuild,
                                 &QPushButton::clicked,
                                 commandCancelBuild->action(),
                                 &QAction::trigger);
            } else {
                this->m_buttonBuild->setEnabled(
                    commandBuild->action()->isEnabled());
                this->setBarIcon(this->m_buttonBuild,
                                 QIcon(":/resources/lucide/hammer.svg"));
                this->m_buttonBuild->setToolTip(Tr::tr("Build"));
                this->m_buttonBuild->disconnect(SIGNAL(clicked()));
                QObject::connect(this->m_buttonBuild,
                                 &QPushButton::clicked,
                                 commandBuild->action(),
                                 &QAction::trigger);
            }
        };

    this->m_buttonBuild = new TitleBarButton(TitleBarButton::Tool, this);
    this->m_buttonBuild->setMinimumSize(QSize(30, 30));
    this->m_buttonBuild->setMaximumSize(QSize(30, 30));
    this->m_buttonBuild->setIconSize(QSize(16, 16));
    QObject::connect(commandBuild->action(),
                     &QAction::changed,
                     this->m_buttonBuild,
                     onModeBarBuildActionChanged);
    QObject::connect(commandCancelBuild->action(),
                     &QAction::changed,
                     this->m_buttonBuild,
                     onModeBarBuildActionChanged);
    onModeBarBuildActionChanged();
    this->m_horizontalLayout->addWidget(m_buttonBuild);

    // Subtle vertical separator between the run/debug/build buttons and the
    // mode buttons.
    auto *separator = new QWidget(this);
    this->m_toolSeparator = separator;
    auto *separatorLayout = new QHBoxLayout(separator);
    separatorLayout->setContentsMargins(8, 0, 8, 0);
    separatorLayout->setSpacing(0);
    this->m_separatorLines.append(new QWidget(separator));
    // One logical pixel wide: on a HiDPI display (e.g. 200% on macOS) this
    // rasterizes to two physical pixels, i.e. a crisp DPR-correct hairline.
    this->m_separatorLines.last()->setFixedWidth(1);
    this->m_separatorLines.last()->setFixedHeight(18);
    separatorLayout->addWidget(this->m_separatorLines.last(), 0, Qt::AlignVCenter);
    this->m_horizontalLayout->addWidget(separator);

    this->m_buttonModeWelcome = new TitleBarButton(TitleBarButton::Tool, this);
    this->m_buttonModeWelcome->setObjectName("ButtonModeWelcome");
    this->m_buttonModeWelcome->setMinimumSize(QSize(30, 30));
    this->m_buttonModeWelcome->setMaximumSize(QSize(30, 30));
    this->m_buttonModeWelcome->setIconSize(QSize(16, 16));
    this->m_buttonModeWelcome->setToolTip(Tr::tr("Welcome Mode"));
    this->setBarIcon(this->m_buttonModeWelcome,
                     QIcon(":/resources/lucide/house.svg"));
    QObject::connect(this->m_buttonModeWelcome,
                     &QPushButton::clicked,
                     this->m_buttonModeWelcome,
                     [] {
                         Core::ModeManager::instance()->activateMode(
                             Core::Constants::MODE_WELCOME);
                     });
    this->m_horizontalLayout->addWidget(this->m_buttonModeWelcome);

    this->m_buttonModeEdit = new TitleBarButton(TitleBarButton::Tool, this);
    this->m_buttonModeEdit->setObjectName("ButtonModeEdit");
    this->m_buttonModeEdit->setMinimumSize(QSize(30, 30));
    this->m_buttonModeEdit->setMaximumSize(QSize(30, 30));
    this->m_buttonModeEdit->setIconSize(QSize(16, 16));
    this->m_buttonModeEdit->setToolTip(Tr::tr("Edit Mode"));
    this->setBarIcon(this->m_buttonModeEdit,
                     QIcon(":/resources/lucide/square-pen.svg"));
    QObject::connect(this->m_buttonModeEdit,
                     &QPushButton::clicked,
                     this->m_buttonModeEdit,
                     [] {
                         Core::ModeManager::instance()->activateMode(
                             Core::Constants::MODE_EDIT);
                     });
    this->m_horizontalLayout->addWidget(this->m_buttonModeEdit);

    this->m_buttonModeDesign = new TitleBarButton(TitleBarButton::Tool, this);
    this->m_buttonModeDesign->setObjectName("ButtonModeDesign");
    this->m_buttonModeDesign->setMinimumSize(QSize(30, 30));
    this->m_buttonModeDesign->setMaximumSize(QSize(30, 30));
    this->m_buttonModeDesign->setEnabled(false);
    this->m_buttonModeDesign->setIconSize(QSize(16, 16));
    this->m_buttonModeDesign->setToolTip(Tr::tr("Design Mode"));
    this->setBarIcon(this->m_buttonModeDesign,
                     QIcon(":/resources/lucide/palette.svg"));
    QObject::connect(this->m_buttonModeDesign,
                     &QPushButton::clicked,
                     this->m_buttonModeDesign,
                     [] {
                         Core::ModeManager::instance()->activateMode(
                             Core::Constants::MODE_DESIGN);
                     });
    this->m_horizontalLayout->addWidget(this->m_buttonModeDesign);

    this->m_buttonModeDebug = new TitleBarButton(TitleBarButton::Tool, this);
    this->m_buttonModeDebug->setObjectName("ButtonModeDebug");
    this->m_buttonModeDebug->setMinimumSize(QSize(30, 30));
    this->m_buttonModeDebug->setMaximumSize(QSize(30, 30));
    this->m_buttonModeDebug->setIconSize(QSize(16, 16));
    this->m_buttonModeDebug->setToolTip(Tr::tr("Debug Mode"));
    this->setBarIcon(this->m_buttonModeDebug,
                     QIcon(":/resources/lucide/bug.svg"));
    QObject::connect(this->m_buttonModeDebug,
                     &QPushButton::clicked,
                     this->m_buttonModeDebug,
                     [] {
                         Core::ModeManager::instance()->activateMode(
                             Debugger::Constants::MODE_DEBUG);
                     });
    this->m_horizontalLayout->addWidget(this->m_buttonModeDebug);

    this->m_buttonModeProfiler = new TitleBarButton(TitleBarButton::Tool, this);
    this->m_buttonModeProfiler->setObjectName("ButtonModeProfiler");
    this->m_buttonModeProfiler->setMinimumSize(QSize(30, 30));
    this->m_buttonModeProfiler->setMaximumSize(QSize(30, 30));
    this->m_buttonModeProfiler->setIconSize(QSize(16, 16));
    this->m_buttonModeProfiler->setToolTip(Tr::tr("Profiler Mode"));
    this->setBarIcon(this->m_buttonModeProfiler,
                     QIcon(":/resources/lucide/timer.svg"));
    QObject::connect(this->m_buttonModeProfiler,
                     &QPushButton::clicked,
                     this->m_buttonModeProfiler,
                     [] {
                         // Profiler::Internal::MODE_PROFILER (not exported)
                         Core::ModeManager::instance()->activateMode(
                             Utils::Id("Profiler"));
                     });
    this->m_horizontalLayout->addWidget(this->m_buttonModeProfiler);

    this->m_buttonModeProjects =
        new TitleBarButton(TitleBarButton::Tool, this);
    this->m_buttonModeProjects->setObjectName("ButtonModeProjects");
    this->m_buttonModeProjects->setMinimumSize(QSize(30, 30));
    this->m_buttonModeProjects->setMaximumSize(QSize(30, 30));
    this->m_buttonModeProjects->setEnabled(false);
    this->m_buttonModeProjects->setIconSize(QSize(16, 16));
    this->m_buttonModeProjects->setToolTip(Tr::tr("Projects Mode"));
    this->setBarIcon(this->m_buttonModeProjects,
                     QIcon(":/resources/lucide/wrench.svg"));
    QObject::connect(this->m_buttonModeProjects,
                     &QPushButton::clicked,
                     this->m_buttonModeProjects,
                     [] {
                         Core::ModeManager::instance()->activateMode(
                             ProjectExplorer::Constants::MODE_SESSION);
                     });
    this->m_horizontalLayout->addWidget(this->m_buttonModeProjects);

    this->m_buttonModeHelp = new TitleBarButton(TitleBarButton::Tool, this);
    this->m_buttonModeHelp->setObjectName("ButtonModeHelp");
    this->m_buttonModeHelp->setMinimumSize(QSize(30, 30));
    this->m_buttonModeHelp->setMaximumSize(QSize(30, 30));
    this->m_buttonModeHelp->setIconSize(QSize(16, 16));
    this->m_buttonModeHelp->setToolTip(Tr::tr("Help Mode"));
    this->setBarIcon(this->m_buttonModeHelp,
                     QIcon(":/resources/lucide/life-buoy.svg"));
    QObject::connect(this->m_buttonModeHelp,
                     &QPushButton::clicked,
                     this->m_buttonModeHelp,
                     [] {
                         Core::ModeManager::instance()->activateMode(
                             Help::Constants::ID_MODE_HELP);
                     });
    this->m_horizontalLayout->addWidget(this->m_buttonModeHelp);

    this->m_buttonModeSettings = new TitleBarButton(TitleBarButton::Tool, this);
    this->m_buttonModeSettings->setObjectName("ButtonModeSettings");
    this->m_buttonModeSettings->setMinimumSize(QSize(30, 30));
    this->m_buttonModeSettings->setMaximumSize(QSize(30, 30));
    this->m_buttonModeSettings->setIconSize(QSize(16, 16));
    this->m_buttonModeSettings->setToolTip(Tr::tr("Preferences Mode"));
    this->setBarIcon(this->m_buttonModeSettings,
                     QIcon(":/resources/lucide/settings.svg"));
    QObject::connect(this->m_buttonModeSettings,
                     &QPushButton::clicked,
                     this->m_buttonModeSettings,
                     [] {
                         Core::ModeManager::instance()->activateMode(
                             Core::Constants::MODE_SETTINGS);
                     });
    this->m_horizontalLayout->addWidget(this->m_buttonModeSettings);

    // A separator and a hamburger menu button at the far right; the hamburger
    // pops up the application menu, which lives elsewhere on macOS.
    {
        auto *endSeparator = new QWidget(this);
        this->m_menuSeparator = endSeparator;
        auto *endSeparatorLayout = new QHBoxLayout(endSeparator);
        endSeparatorLayout->setContentsMargins(8, 0, 8, 0);
        endSeparatorLayout->setSpacing(0);
        auto *endSeparatorLine = new QWidget(endSeparator);
        endSeparatorLine->setFixedWidth(1);
        endSeparatorLine->setFixedHeight(18);
        endSeparatorLayout->addWidget(endSeparatorLine, 0, Qt::AlignVCenter);
        this->m_horizontalLayout->addWidget(endSeparator);
        this->m_separatorLines.append(endSeparatorLine);

        this->m_buttonMenu = new TitleBarButton(TitleBarButton::Tool, this);
        this->m_buttonMenu->setObjectName("ButtonMenu");
        this->m_buttonMenu->setMinimumSize(QSize(30, 30));
        this->m_buttonMenu->setMaximumSize(QSize(30, 30));
        this->m_buttonMenu->setIconSize(QSize(16, 16));
        this->m_buttonMenu->setToolTip(Tr::tr("Application Menu"));
        this->setBarIcon(this->m_buttonMenu,
                         QIcon(":/resources/lucide/menu.svg"));
        QObject::connect(this->m_buttonMenu,
                         &QPushButton::clicked,
                         this,
                         &TitleBar::showApplicationMenu);
        this->m_horizontalLayout->addWidget(this->m_buttonMenu);

        // A little padding so the hamburger is not flush against the window's
        // rounded top-right corner.
        auto *rightPadding = new QWidget(this);
        rightPadding->setFixedWidth(8);
        this->m_horizontalLayout->addWidget(rightPadding);
    }

    QObject::connect(Core::ModeManager::instance(),
                     &Core::ModeManager::currentModeChanged,
                     this,
                     [this](Utils::Id mode, Utils::Id) {
                         this->resetModeButtonStates();
                         if (mode == Core::Constants::MODE_WELCOME) {
                             this->m_buttonModeWelcome->setKeepDown(true);
                         } else if (mode == Core::Constants::MODE_EDIT) {
                             this->m_buttonModeEdit->setKeepDown(true);
                         } else if (mode == Core::Constants::MODE_DESIGN) {
                             this->m_buttonModeDesign->setKeepDown(true);
                        } else if (mode == Debugger::Constants::MODE_DEBUG) {
                            this->m_buttonModeDebug->setKeepDown(true);
                        } else if (mode == Utils::Id("Profiler")) {
                            this->m_buttonModeProfiler->setKeepDown(true);
                        } else if (mode == Core::Constants::MODE_SETTINGS) {
                            this->m_buttonModeSettings->setKeepDown(true);
                        } else if (mode ==
                                   ProjectExplorer::Constants::MODE_SESSION) {
                            this->m_buttonModeProjects->setKeepDown(true);
                        } else if (mode == Help::Constants::ID_MODE_HELP) {
                            this->m_buttonModeHelp->setKeepDown(true);
                        }
                     });

    QObject::connect(ProjectExplorer::ProjectManager::instance(),
                     &ProjectExplorer::ProjectManager::projectAdded,
                     this,
                     [this](ProjectExplorer::Project *) {
                         this->m_buttonModeProjects->setEnabled(true);
                     });

    QObject::connect(
        ProjectExplorer::ProjectManager::instance(),
        &ProjectExplorer::ProjectManager::projectRemoved,
        this,
        [this](ProjectExplorer::Project *) {
            this->m_buttonModeProjects->setEnabled(
                ProjectExplorer::ProjectManager::instance()->hasProjects());
        });

    QTimer::singleShot(0, this, [this]() {
        QObject::connect(Core::DesignMode::instance(),
                         &Core::IMode::enabledStateChanged,
                         this,
                         [this](bool enabled) {
                             this->m_buttonModeDesign->setEnabled(enabled);
                         });
    });

    int captionButtonsWidth = 0;
    switch (this->m_captionButtonStyle) {
    case CaptionButtonStyle::linux: {
        captionButtonsWidth = 30;
        break;
    }
    case CaptionButtonStyle::win: {
        captionButtonsWidth = 46;
        break;
    }
    case CaptionButtonStyle::mac: {
        captionButtonsWidth = 22;
        break;
    }
    }

    this->m_buttonMinimize =
        new TitleBarButton(TitleBarButton::Minimize, this);
    this->m_buttonMinimize->setObjectName("ButtonMinimize");
    this->m_buttonMinimize->setMinimumSize(QSize(captionButtonsWidth, 30));
    this->m_buttonMinimize->setMaximumSize(QSize(captionButtonsWidth, 30));
    this->m_buttonMinimize->setFocusPolicy(Qt::NoFocus);
    this->m_buttonMinimize->setIconSize(
        this->m_captionButtonStyle == CaptionButtonStyle::mac ? QSize(14, 14)
                                                              : QSize(12, 12));
    this->m_horizontalLayout->addWidget(this->m_buttonMinimize);
    connect(this->m_buttonMinimize, &QPushButton::clicked, this, [this]() {
        emit this->minimizeClicked();
    });

    this->m_buttonMaximizeRestore =
        new TitleBarButton(TitleBarButton::MaximizeRestore, this);
    this->m_buttonMaximizeRestore->setObjectName("ButtonMaximizeRestore");
    this->m_buttonMaximizeRestore->setMinimumSize(
        QSize(captionButtonsWidth, 30));
    this->m_buttonMaximizeRestore->setMaximumSize(
        QSize(captionButtonsWidth, 30));
    this->m_buttonMaximizeRestore->setFocusPolicy(Qt::NoFocus);
    this->m_buttonMaximizeRestore->setIconSize(
        this->m_captionButtonStyle == CaptionButtonStyle::mac ? QSize(14, 14)
                                                              : QSize(12, 12));
    this->m_horizontalLayout->addWidget(this->m_buttonMaximizeRestore);
    connect(this->m_buttonMaximizeRestore,
            &QPushButton::clicked,
            this,
            [this]() { emit this->maximizeRestoreClicked(); });

    this->m_buttonClose = new TitleBarButton(TitleBarButton::Close, this);
    this->m_buttonClose->setObjectName("ButtonClose");
    this->m_buttonClose->setMinimumSize(QSize(captionButtonsWidth, 30));
    this->m_buttonClose->setMaximumSize(QSize(captionButtonsWidth, 30));
    this->m_buttonClose->setFocusPolicy(Qt::NoFocus);
    this->m_buttonClose->setIconSize(
        this->m_captionButtonStyle == CaptionButtonStyle::mac ? QSize(14, 14)
                                                              : QSize(12, 12));
    this->m_horizontalLayout->addWidget(this->m_buttonClose);
    connect(this->m_buttonClose, &QPushButton::clicked, this, [this]() {
        emit this->closeClicked();
    });

    this->setAutoFillBackground(true);

    this->placeCaptionButtons();
    this->applyItemVisibility();

    connect(QGuiApplication::styleHints(),
            &QStyleHints::colorSchemeChanged,
            this,
            [this](Qt::ColorScheme) { this->updateBarColors(); });

    // Re-resolve the theme-derived colors (Auto mode background, icon tint,
    // separators, ...) whenever the user switches the Qt Creator theme.
    Utils::ThemeManager::onChanged(
        this,
        QStringLiteral("TitleBar"),
        [this] { this->updateBarColors(); });

    this->updateBarColors();
    this->setActive(this->window()->isActiveWindow());
    this->setMaximized(static_cast<bool>(this->window()->windowState() &
                                         Qt::WindowMaximized));

    // Track window activation so the caption buttons show colored (active) or
    // gray (inactive) icons; on macOS watch the window's activation events.
    this->window()->installEventFilter(this);
}

#ifdef _WIN32
std::optional<QColor> TitleBar::readDWMColorizationColor() {
    auto handleKey = ::HKEY();
    auto regOpenResult = ::RegOpenKeyExW(HKEY_CURRENT_USER,
                                         L"SOFTWARE\\Microsoft\\Windows\\DWM",
                                         0,
                                         KEY_READ,
                                         &handleKey);
    if (regOpenResult != ERROR_SUCCESS) {
        return std::nullopt;
    }
    auto value = ::DWORD();
    auto dwordBufferSize = ::DWORD(sizeof(::DWORD));
    auto regQueryResult = ::RegQueryValueExW(handleKey,
                                             L"ColorizationColor",
                                             nullptr,
                                             nullptr,
                                             reinterpret_cast<LPBYTE>(&value),
                                             &dwordBufferSize);
    if (regQueryResult != ERROR_SUCCESS) {
        return std::nullopt;
    }
    return QColor(static_cast<QRgb>(value));
}
#endif

TitleBar::~TitleBar() {
#if !defined(__APPLE__)
    auto *mainWindow = qobject_cast<QMainWindow *>(this->window());
    if (mainWindow != nullptr) {
        mainWindow->setMenuBar(this->m_menuBar);
    }
#endif
    this->m_menuBar = nullptr;
}

#if !defined(_WIN32)
void TitleBar::mousePressEvent(QMouseEvent *event) {
    // Use Qt's client-side decoration API so the window manager moves the
    // window when the title bar is dragged (native on XCB and Cocoa).
    if (event->button() == Qt::LeftButton) {
        if (QWindow *window = this->window()->windowHandle())
            window->startSystemMove();
        return;
    }
    QWidget::mousePressEvent(event);
}
#endif

void TitleBar::paintEvent([[maybe_unused]] QPaintEvent *event) {
    QStyleOption styleOption;
    styleOption.initFrom(this);
    styleOption.state = QStyle::State_Enabled;
    auto painter = QPainter(this);
    this->style()->drawPrimitive(
        QStyle::PE_Widget, &styleOption, &painter, this);

    // Draw a subtle 1px separator line along the bottom edge, like the native
    // macOS title bar, to visually separate it from the window content below.
    painter.setPen(this->separatorColor());
    painter.drawLine(0, this->height() - 1, this->width(), this->height() - 1);
}

bool TitleBar::isDarkMode() const {
    // Whether the title bar background is dark, decided by the luminance of
    // the resolved background color, so icons and highlights keep contrasting.
    const QColor bg = this->resolvedActiveColor();
    const double luminance = 0.299 * bg.red() + 0.587 * bg.green()
                             + 0.114 * bg.blue();
    return luminance < 128.0;
}

QColor TitleBar::resolvedActiveColor() const {
    // A custom color (when enabled) overrides everything.
    if (this->m_customTitleBarColor.isValid())
        return this->m_customTitleBarColor;

    switch (this->m_colorMode) {
    case TitleBarColorMode::Light:
#ifdef __APPLE__
        // Native macOS light-mode title bars are white and blend seamlessly
        // with the window content.
        return QColor(255, 255, 255);
#else
        return QColor(236, 236, 236);
#endif
    case TitleBarColorMode::Dark:
#ifdef _WIN32
        if (auto maybeColor = this->readDWMColorizationColor())
            return *maybeColor;
#endif
        return QColor(40, 44, 52);
    case TitleBarColorMode::Auto:
    default:
        // Follow the Qt Creator theme's window background so the bar blends
        // with the window content and adapts to the theme / color scheme.
        return Utils::creatorColor(Utils::Theme::PaletteWindow);
    }
}

QColor TitleBar::resolvedInactiveColor() const {
    if (this->m_customTitleBarColor.isValid()) {
        // Dim the custom color slightly for the inactive state so the
        // active/inactive difference stays subtle but visible.
        const QColor &c = this->m_customTitleBarColor;
        const double luminance = 0.299 * c.red() + 0.587 * c.green()
                                 + 0.114 * c.blue();
        return luminance < 128.0 ? c.lighter(115) : c.darker(107);
    }

    switch (this->m_colorMode) {
    case TitleBarColorMode::Light:
        return QColor(246, 246, 246);
    case TitleBarColorMode::Dark:
        return QColor(33, 37, 43);
    case TitleBarColorMode::Auto:
    default:
        return Utils::creatorColor(Utils::Theme::PaletteWindowDisabled);
    }
}

QColor TitleBar::titleTextColor(bool active) const {
    // In Auto mode (no custom color) use the theme's text colors: the normal
    // foreground when active, a muted variant when inactive.
    if (!this->m_customTitleBarColor.isValid()
        && this->m_colorMode == TitleBarColorMode::Auto) {
        return Utils::creatorColor(active ? Utils::Theme::Token_Text_Muted
                                          : Utils::Theme::Token_Text_Subtle);
    }
    // Otherwise derive a contrasting color from the bar's luminance.
    const bool dark = this->isDarkMode();
    if (dark)
        return active ? QColor(224, 227, 232) : QColor(139, 144, 153);
    return active ? QColor(38, 42, 50) : QColor(141, 145, 153);
}

QColor TitleBar::iconColor() const {
    // In Auto mode use the theme's icon color (IconsBaseColor); for fixed
    // Light/Dark bars or a custom color, derive a contrast from the luminance.
    if (!this->m_customTitleBarColor.isValid()
        && this->m_colorMode == TitleBarColorMode::Auto)
        return Utils::creatorColor(Utils::Theme::IconsBaseColor);
    return this->isDarkMode() ? QColor(171, 178, 191)  // OneDark fg gray
                              : QColor(59, 64, 72);    // dark gray for light bars
}

QColor TitleBar::separatorColor() const {
    // In Auto mode use the theme's subtle stroke color for separators;
    // otherwise a translucent overlay contrasting with the bar's luminance.
    if (!this->m_customTitleBarColor.isValid()
        && this->m_colorMode == TitleBarColorMode::Auto)
        return Utils::creatorColor(Utils::Theme::Token_Stroke_Subtle);
    return this->isDarkMode() ? QColor(255, 255, 255, 40)
                              : QColor(0, 0, 0, 40);
}

void TitleBar::setBarIcon(TitleBarButton *button, const QIcon &icon) {
    for (auto &tintedButton : this->m_tintedButtons) {
        if (tintedButton.button == button) {
            tintedButton.source = icon;
            button->setIcon(tintedIcon(icon, this->iconColor()));
            return;
        }
    }
    this->m_tintedButtons.append({button, icon});
    button->setIcon(tintedIcon(icon, this->iconColor()));
}

void TitleBar::applyIconColors() {
    for (auto &tintedButton : this->m_tintedButtons)
        tintedButton.button->setIcon(
            tintedIcon(tintedButton.source, this->iconColor()));
}

void TitleBar::updateBarColors() {
    this->m_activeColor = this->resolvedActiveColor();

    // Pick a hover color that contrasts with the bar.
    this->m_hoverColor = this->isDarkMode() ? QColor(255, 255, 255, 20)
                                            : QColor(0, 0, 0, 14);
    for (TitleBarButton *button : this->findChildren<TitleBarButton *>())
        button->setHoverColor(this->m_hoverColor);

    // The keepDown accent border uses the same highlight color as the real
    // Qt Creator mode selector (green in the default theme).
    const QColor accentColor =
        Utils::creatorColor(Utils::Theme::FancyToolButtonHighlightColor);
    for (TitleBarButton *button : this->findChildren<TitleBarButton *>())
        button->setAccentColor(accentColor);

    const QColor separatorColor = this->separatorColor();
    const QString separatorStyle = QStringLiteral("background-color: %1;")
                                       .arg(separatorColor.name(QColor::HexArgb));
    for (QWidget *separatorLine : this->m_separatorLines)
        separatorLine->setStyleSheet(separatorStyle);

    this->applyIconColors();
    // setActive() below pushes the colors to the target selector as well.
    this->setActive(this->m_active);
}

bool TitleBar::isActive() const {
    return this->m_active;
}

void TitleBar::setActive(bool active) {
    this->m_active = active;
    auto palette = this->palette();
    palette.setColor(
        QPalette::Window,
        active ? this->resolvedActiveColor() : this->resolvedInactiveColor());
    this->setPalette(palette);

    if (this->m_titleLabel) {
        this->m_titleLabel->setStyleSheet(QStringLiteral("color: %1;")
                                              .arg(this->titleTextColor(active)
                                                       .name(QColor::HexArgb)));
    }
    if (this->m_targetSelector)
        this->m_targetSelector->updateColors(this->titleTextColor(active),
                                             this->m_hoverColor);

    auto iconsPaths =
        Internal::captionIconPathsForState(this->m_active,
                                           this->m_maximized,
                                           false,
                                           false,
                                           this->m_captionButtonStyle);

    this->m_buttonMinimize->setIcon(QIcon(iconsPaths[0].toString()));
    this->m_buttonMaximizeRestore->setIcon(QIcon(iconsPaths[1].toString()));
    this->m_buttonClose->setIcon(QIcon(iconsPaths[2].toString()));
}

bool TitleBar::isMaximized() const {
    return this->m_maximized;
}

void TitleBar::setMaximized(bool maximized) {
    this->m_maximized = maximized;
    auto iconsPaths =
        Internal::captionIconPathsForState(this->m_active,
                                           this->m_maximized,
                                           false,
                                           false,
                                           this->m_captionButtonStyle);

    this->m_buttonMinimize->setIcon(QIcon(iconsPaths[0].toString()));
    this->m_buttonMaximizeRestore->setIcon(QIcon(iconsPaths[1].toString()));
    this->m_buttonClose->setIcon(QIcon(iconsPaths[2].toString()));
}

void TitleBar::setMinimizable(bool on) {
    this->m_buttonMinimize->setVisible(on);
}

void TitleBar::setMaximizable(bool on) {
    this->m_buttonMaximizeRestore->setVisible(on);
}

QColor TitleBar::activeColor() {
    return this->m_activeColor;
}

void TitleBar::setActiveColor(const QColor &activeColor) {
    this->m_activeColor = activeColor;
    this->update();
}

QColor TitleBar::hoverColor() const {
    return this->m_hoverColor;
}

void TitleBar::setHoverColor(QColor hoverColor) {
    this->m_hoverColor = std::move(hoverColor);
    this->m_buttonMinimize->setHoverColor(this->m_hoverColor);
    this->m_buttonMaximizeRestore->setHoverColor(this->m_hoverColor);
}

CaptionButtonStyle TitleBar::captionButtonStyle() const {
    return this->m_captionButtonStyle;
}

void TitleBar::setCaptionButtonStyle(CaptionButtonStyle captionButtonStyle) {
    this->m_captionButtonStyle = captionButtonStyle;

    auto iconSize = this->m_captionButtonStyle == CaptionButtonStyle::mac
                        ? QSize(14, 14)
                        : QSize(12, 12);
    int requiredWidth = 0;
    switch (this->m_captionButtonStyle) {
    case CaptionButtonStyle::linux: {
        requiredWidth = 30;
        break;
    }
    case CaptionButtonStyle::win: {
        requiredWidth = 46;
        break;
    }
    case CaptionButtonStyle::mac: {
        requiredWidth = 22;
        break;
    }
    }
    this->m_buttonMinimize->setIconSize(iconSize);
    this->m_buttonMinimize->setMinimumWidth(requiredWidth);
    this->m_buttonMinimize->setMaximumWidth(requiredWidth);
    this->m_buttonMaximizeRestore->setIconSize(iconSize);
    this->m_buttonMaximizeRestore->setMinimumWidth(requiredWidth);
    this->m_buttonMaximizeRestore->setMaximumWidth(requiredWidth);
    this->m_buttonClose->setIconSize(iconSize);
    this->m_buttonClose->setMinimumWidth(requiredWidth);
    this->m_buttonClose->setMaximumWidth(requiredWidth);

    auto iconsPaths =
        Internal::captionIconPathsForState(this->m_active,
                                           this->m_maximized,
                                           false,
                                           false,
                                           this->m_captionButtonStyle);

    this->m_buttonMinimize->setIcon(QIcon(iconsPaths[0].toString()));
    this->m_buttonMaximizeRestore->setIcon(QIcon(iconsPaths[1].toString()));
    this->m_buttonClose->setIcon(QIcon(iconsPaths[2].toString()));

    this->placeCaptionButtons();
}

TitleBarColorMode TitleBar::colorMode() const {
    return this->m_colorMode;
}

void TitleBar::setColorMode(TitleBarColorMode colorMode) {
    if (this->m_colorMode == colorMode)
        return;
    this->m_colorMode = colorMode;
    this->updateBarColors();
}

void TitleBar::setCustomTitleBarColor(const QColor &color) {
    if (this->m_customTitleBarColor == color)
        return;
    this->m_customTitleBarColor = color;
    this->updateBarColors();
}

void TitleBar::setCenterWindowTitle(bool center) {
    if (this->m_titleLabel)
        this->m_titleLabel->setAlignment(
            center ? (Qt::AlignHCenter | Qt::AlignVCenter)
                   : (Qt::AlignLeft | Qt::AlignVCenter));
}

void TitleBar::applyItemVisibility() {
    Internal::CSDSettings *settings = Internal::CSDSettings::instance();

    const bool showCaptionIcon =
        settings->isItemVisible(TitleBarItem::CaptionIcon);
    const bool showRun = settings->isItemVisible(TitleBarItem::RunButton);
    const bool showDebug = settings->isItemVisible(TitleBarItem::DebugButton);
    const bool showBuild = settings->isItemVisible(TitleBarItem::BuildButton);
    const bool showMenu = settings->isItemVisible(TitleBarItem::MenuButton);
    const bool showModeWelcome =
        settings->isItemVisible(TitleBarItem::ModeWelcome);
    const bool showModeEdit = settings->isItemVisible(TitleBarItem::ModeEdit);
    const bool showModeDesign =
        settings->isItemVisible(TitleBarItem::ModeDesign);
    const bool showModeDebug =
        settings->isItemVisible(TitleBarItem::ModeDebug);
    const bool showModeProfiler =
        settings->isItemVisible(TitleBarItem::ModeProfiler);
    const bool showModeProjects =
        settings->isItemVisible(TitleBarItem::ModeProjects);
    const bool showModeSettings =
        settings->isItemVisible(TitleBarItem::ModeSettings);
    const bool showModeHelp = settings->isItemVisible(TitleBarItem::ModeHelp);

    this->m_buttonCaptionIcon->setVisible(showCaptionIcon);
    if (this->m_titleLabel)
        this->m_titleLabel->setVisible(
            settings->isItemVisible(TitleBarItem::WindowTitle));
    this->m_buttonRun->setVisible(showRun);
    this->m_buttonDebug->setVisible(showDebug);
    this->m_buttonBuild->setVisible(showBuild);
    this->m_buttonMenu->setVisible(showMenu);
    if (this->m_targetSelector) {
        const bool showTargetSelector =
            settings->isItemVisible(TitleBarItem::TargetSelector);
        this->m_targetSelector->setVisible(showTargetSelector);
        if (this->m_targetSelectorSpacing)
            this->m_targetSelectorSpacing->setVisible(showTargetSelector);
    }

    this->m_buttonModeWelcome->setVisible(showModeWelcome);
    this->m_buttonModeEdit->setVisible(showModeEdit);
    this->m_buttonModeDesign->setVisible(showModeDesign);
    this->m_buttonModeDebug->setVisible(showModeDebug);
    this->m_buttonModeProfiler->setVisible(showModeProfiler);
    this->m_buttonModeProjects->setVisible(showModeProjects);
    this->m_buttonModeSettings->setVisible(showModeSettings);
    this->m_buttonModeHelp->setVisible(showModeHelp);

    // The separators only make sense while both sides they separate are
    // visible.
    const bool anyToolButton = showRun || showDebug || showBuild;
    const bool anyModeButton = showModeWelcome || showModeEdit
                               || showModeDesign || showModeDebug
                               || showModeProfiler || showModeProjects
                               || showModeSettings || showModeHelp;
    if (this->m_toolSeparator)
        this->m_toolSeparator->setVisible(anyToolButton && anyModeButton);
    if (this->m_menuSeparator)
        this->m_menuSeparator->setVisible(showMenu);
}

void TitleBar::updateWindowTitle() {
    if (!this->m_titleLabel)
        return;
    const QString fullTitle = this->window()->windowTitle();
    const int width = this->m_titleLabel->width();
    if (width > 0) {
        const QFontMetrics fm(this->m_titleLabel->font());
        this->m_titleLabel->setText(
            fm.elidedText(fullTitle, Qt::ElideRight, width));
    } else {
        this->m_titleLabel->setText(fullTitle);
    }
}

void TitleBar::placeCaptionButtons() {
    // On macOS the caption buttons belong to the left (like the native
    // traffic light buttons); everywhere else they stay on the right.
    const bool onLeft = this->m_captionButtonStyle == CaptionButtonStyle::mac;

    for (TitleBarButton *button : {this->m_buttonMinimize,
                                   this->m_buttonMaximizeRestore,
                                   this->m_buttonClose}) {
        this->m_horizontalLayout->removeWidget(button);
    }

    if (onLeft) {
        // Native macOS traffic-light order: close, minimize, maximize.
        this->m_horizontalLayout->insertWidget(1, this->m_buttonClose);
        this->m_horizontalLayout->insertWidget(2, this->m_buttonMinimize);
        this->m_horizontalLayout->insertWidget(3, this->m_buttonMaximizeRestore);
    } else {
        this->m_horizontalLayout->addWidget(this->m_buttonMinimize);
        this->m_horizontalLayout->addWidget(this->m_buttonMaximizeRestore);
        this->m_horizontalLayout->addWidget(this->m_buttonClose);
    }
}

namespace {

// Recursively mirrors the structure of `source` into `dest`, sharing the
// QActions (state stays in sync with the menu bar) without reparenting menus.
void mirrorMenu(const QMenu *source, QMenu *dest)
{
    for (QAction *action : source->actions()) {
        if (action->isSeparator()) {
            dest->addSeparator();
        } else if (QMenu *subMenu = action->menu()) {
            QMenu *newSub = dest->addMenu(action->text());
            newSub->setIcon(action->icon());
            mirrorMenu(subMenu, newSub);
        } else {
            dest->addAction(action);
        }
    }
}

} // namespace

void TitleBar::showApplicationMenu()
{
    // On macOS the menu bar is the system menu bar, not attached to the main
    // window; the ActionManager's MENU_BAR container is authoritative.
    Core::ActionContainer *menuBarContainer =
        Core::ActionManager::actionContainer(Core::Constants::MENU_BAR);
    QMenuBar *menuBar = menuBarContainer ? menuBarContainer->menuBar() : nullptr;
    if (!menuBar || !this->m_buttonMenu)
        return;

    QMenu popup;
    for (QAction *action : menuBar->actions()) {
        if (QMenu *topMenu = action->menu()) {
            QMenu *sub = popup.addMenu(action->text());
            sub->setIcon(action->icon());
            mirrorMenu(topMenu, sub);
        }
    }
    if (popup.isEmpty())
        return;

    // Drop the menu down from the hamburger button, right-aligned to it so it
    // does not run off the right edge of the screen.
    const QPoint bottomLeft =
        this->m_buttonMenu->mapToGlobal(QPoint(0, this->m_buttonMenu->height()));
    const int x = bottomLeft.x() + this->m_buttonMenu->width()
                  - popup.sizeHint().width();
    popup.exec(QPoint(x, bottomLeft.y()));
}

void TitleBar::onWindowStateChange(Qt::WindowStates state) {
    this->setActive(this->window()->isActiveWindow());
    this->setMaximized(static_cast<bool>(state & Qt::WindowMaximized));
}

bool TitleBar::eventFilter(QObject *watched, QEvent *event) {
    if (watched == this->window()) {
        switch (event->type()) {
        case QEvent::WindowActivate:
        case QEvent::WindowDeactivate:
            this->setActive(this->window()->isActiveWindow());
            break;
        case QEvent::WindowTitleChange:
            this->updateWindowTitle();
            break;
        default:
            break;
        }
    } else if (watched == this->m_titleLabel
               && event->type() == QEvent::Resize) {
        // Re-elide the title to the label's new width.
        this->updateWindowTitle();
    }
    return QWidget::eventFilter(watched, event);
}

bool TitleBar::hovered() const {
    auto cursorPos = QCursor::pos();
    bool hovered = this->rect().contains(this->mapFromGlobal(cursorPos));
    if (!hovered) {
        return false;
    }

    if (this->m_menuBar
        && this->m_menuBar->rect().contains(
               this->m_menuBar->mapFromGlobal(cursorPos))) {
        return false;
    }

    for (const TitleBarButton *btn : this->findChildren<TitleBarButton *>()) {
        bool btnHovered = btn->rect().contains(btn->mapFromGlobal(cursorPos));
        if (btnHovered) {
            return false;
        }
    }
    return true;
}

bool TitleBar::isCaptionButtonHovered() const {
    return this->m_buttonMinimize->underMouse() ||
           this->m_buttonMaximizeRestore->underMouse() ||
           this->m_buttonClose->underMouse();
}

void TitleBar::triggerCaptionRepaint() {
    this->m_buttonMinimize->update();
    this->m_buttonMaximizeRestore->update();
    this->m_buttonClose->update();
}

void TitleBar::resetModeButtonStates() {
    this->m_buttonModeWelcome->setKeepDown(false);
    this->m_buttonModeEdit->setKeepDown(false);
    this->m_buttonModeDesign->setKeepDown(false);
    this->m_buttonModeDebug->setKeepDown(false);
    this->m_buttonModeProfiler->setKeepDown(false);
    this->m_buttonModeSettings->setKeepDown(false);
    this->m_buttonModeProjects->setKeepDown(false);
    this->m_buttonModeHelp->setKeepDown(false);
}

namespace Internal {

std::array<QStringView, 3> captionIconPathsForState(bool active,
                                                    bool maximized,
                                                    bool hovered,
                                                    bool pressed,
                                                    CaptionButtonStyle style) {
    std::array<QStringView, 3> buf;

    switch (style) {
    case CaptionButtonStyle::linux: {
        if (active || hovered) {
            buf[0] = u":/resources/titlebar/custom/chrome-minimize-dark.svg";
            if (maximized) {
                buf[1] =
                    u":/resources/titlebar/custom/chrome-restore-dark.svg";
            } else {
                buf[1] =
                    u":/resources/titlebar/custom/chrome-maximize-dark.svg";
            }
            if (hovered) {
                buf[2] = u":/resources/titlebar/custom/chrome-close-light.svg";
            } else {
                buf[2] = u":/resources/titlebar/custom/chrome-close-dark.svg";
            }
        } else {
            buf[0] = u":/resources/titlebar/custom/"
                     u"chrome-minimize-dark-disabled.svg";
            if (maximized) {
                buf[1] = u":/resources/titlebar/custom/"
                         u"chrome-restore-dark-disabled.svg";
            } else {
                buf[1] = u":/resources/titlebar/custom/"
                         u"chrome-maximize-dark-disabled.svg";
            }
            buf[2] =
                u":/resources/titlebar/custom/chrome-close-dark-disabled.svg";
        }
        break;
    }
    case CaptionButtonStyle::win: {
        if (active || hovered) {
            buf[0] = u":/resources/titlebar/win/chrome-minimize-dark.svg";
            if (maximized) {
                buf[1] = u":/resources/titlebar/win/chrome-restore-dark.svg";
            } else {
                buf[1] = u":/resources/titlebar/win/chrome-maximize-dark.svg";
            }
            if (hovered) {
                buf[2] = u":/resources/titlebar/win/chrome-close-light.svg";
            } else {
                buf[2] = u":/resources/titlebar/win/chrome-close-dark.svg";
            }
        } else {
            buf[0] =
                u":/resources/titlebar/win/chrome-minimize-dark-disabled.svg";
            if (maximized) {
                buf[1] = u":/resources/titlebar/win/"
                         u"chrome-restore-dark-disabled.svg";
            } else {
                buf[1] = u":/resources/titlebar/win/"
                         u"chrome-maximize-dark-disabled.svg";
            }
            buf[2] =
                u":/resources/titlebar/win/chrome-close-dark-disabled.svg";
        }
        break;
    }
    case CaptionButtonStyle::mac: {
        if (pressed) {
            buf[0] = u":/resources/titlebar/mac/minimize-pressed.svg";
            if (maximized) {
                buf[1] = u":/resources/titlebar/mac/"
                         "maximize-restore-maximized-pressed.svg";
            } else {
                buf[1] = u":/resources/titlebar/mac/"
                         u"maximize-restore-normal-pressed.svg";
            }
            buf[2] = u":/resources/titlebar/mac/close-pressed.svg";
        } else {
            if (hovered) {
                buf[0] = u":/resources/titlebar/mac/minimize-hovered.svg";
                if (maximized) {
                    buf[1] = u":/resources/titlebar/mac/"
                             u"maximize-restore-maximized-hovered.svg";
                } else {
                    buf[1] = u":/resources/titlebar/mac/"
                             u"maximize-restore-normal-hovered.svg";
                }
                buf[2] = u":/resources/titlebar/mac/close-hovered.svg";
            } else {
                if (active) {
                    buf[0] = u":/resources/titlebar/mac/minimize.svg";
                    buf[1] = u":/resources/titlebar/mac/maximize-restore.svg";
                    buf[2] = u":/resources/titlebar/mac/close.svg";
                } else {
                    buf[0] = u":/resources/titlebar/mac/inactive.svg";
                    buf[1] = u":/resources/titlebar/mac/inactive.svg";
                    buf[2] = u":/resources/titlebar/mac/inactive.svg";
                }
            }
        }
        break;
    }
    }

    return buf;
}

} // namespace Internal

} // namespace CSD

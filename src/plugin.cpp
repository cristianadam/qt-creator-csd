#include "plugin.h"

#include "csdsettings.h"
#include "csdtitlebar.h"
#include "csdtitlebarbutton.h"
#ifdef __APPLE__
#include "csdcornersstyle.h"
#include "maccorners.h"

#include <coreplugin/manhattanstyle.h>

#include <QApplication>
#include <QProxyStyle>
#endif

#include <coreplugin/coreicons.h>
#include <coreplugin/icore.h>

#include <QColor>
#include <QMainWindow>
#include <QGuiApplication>
#include <QBoxLayout>

inline void init_resource() {
    Q_INIT_RESOURCE(csd);
}

namespace CSD::Internal {

CSDPlugin::CSDPlugin() noexcept {
    init_resource();
#ifdef _WIN32
    this->m_filter = new Win32ClientSideDecorationFilter(this);
    QCoreApplication::instance()->installNativeEventFilter(this->m_filter);
#elif !defined(__APPLE__)
    this->m_filter = new LinuxClientSideDecorationFilter(this);
#endif
}

CSDPlugin::~CSDPlugin() noexcept = default;

Utils::Result<> CSDPlugin::initialize(const QStringList &arguments) {
    // Session-only title bar color from "-csd-color <color>"; takes
    // precedence over the persisted setting and is never written back.
    for (int i = 0; i < arguments.size(); ++i) {
        if (arguments.at(i) == QLatin1String("-csd-color")
            && i + 1 < arguments.size()) {
            const QColor color(arguments.at(i + 1));
            if (color.isValid())
                this->m_sessionColor = color;
            ++i;
        }
    }
    return this->IPlugin::initialize(arguments);
}

void CSDPlugin::initialize() {
    // Registers the settings page and reads the persisted settings.
    CSDSettings::instance();

    QMainWindow *mainWindow = Core::ICore::mainWindow();
    if (!mainWindow)
        return;

    // Wrap the central widget in a zero-margin layout so the title bar can be
    // inserted above it (what the former "layoutsupport" plugin used to do).
    this->m_wrapper = new QWidget(mainWindow);
    this->m_wrapper->setObjectName("CSDWrapper");
    this->m_wrapper->setMinimumHeight(0);

    auto *wrapperLayout = new QVBoxLayout(this->m_wrapper);
    wrapperLayout->setSpacing(0);
    wrapperLayout->setContentsMargins(0, 0, 0, 0);
    wrapperLayout->addWidget(mainWindow->centralWidget());
    mainWindow->setCentralWidget(this->m_wrapper);
    mainWindow->layout()->setSpacing(0);

#ifdef __APPLE__
    // Keep the rounded window corners intact: chain a thin proxy style (see
    // csdcornersstyle) under ManhattanStyle to re-assert the clip after each draw.
    if (auto *manhattan = qobject_cast<Core::ManhattanStyle *>(
            QApplication::style())) {
        if (QStyle *base = manhattan->baseStyle())
            manhattan->setBaseStyle(new CSDCornersStyle(base));
    }

    // Replace the native macOS title bar with the custom one; the window stays
    // resizable and movable via QWindow::startSystemMove().
    mainWindow->setWindowFlag(Qt::FramelessWindowHint, true);
    // Round the borderless window's corners like native macOS windows; the
    // rounding is re-applied automatically when AppKit swaps layers.
    this->applyCornerRadius();
#endif

    this->m_titleBar = new TitleBar(CSDSettings::captionButtonStyle(),
                                    CSDSettings::titleBarColorMode(),
                                    Core::Icons::QTCREATORLOGO_BIG.icon(),
                                    this->m_wrapper);
    wrapperLayout->insertWidget(0, this->m_titleBar);
    this->applyTitleBarSettings();

    QObject::connect(
        this->m_titleBar, &TitleBar::minimizeClicked, this, [mainWindow]() {
            mainWindow->setWindowState(mainWindow->windowState() |
                                       Qt::WindowMinimized);
        });
    QObject::connect(this->m_titleBar,
                     &TitleBar::maximizeRestoreClicked,
                     this,
                     [mainWindow]() {
                         mainWindow->setWindowState(mainWindow->windowState() ^
                                                    Qt::WindowMaximized);
                     });
    QObject::connect(this->m_titleBar,
                     &TitleBar::closeClicked,
                     mainWindow,
                     &QWidget::close);

#if !defined(__APPLE__)
    if (this->m_filter) {
#ifdef _WIN32
        this->m_filter->apply(
            mainWindow,
            [this]() { return this->m_titleBar->hovered(); },
            [this]() {
                const bool on =
                    this->m_titleBar->window()->isActiveWindow();
                this->m_titleBar->setActive(on);
            },
            [this]() {
                this->m_titleBar->onWindowStateChange(
                    this->m_titleBar->window()->windowState());
            });
#else
        this->m_filter->apply(
            mainWindow,
            [this]() {
                const bool on =
                    this->m_titleBar->window()->isActiveWindow();
                this->m_titleBar->setActive(on);
            },
            [this]() {
                this->m_titleBar->onWindowStateChange(
                    this->m_titleBar->window()->windowState());
            });
#endif
    }
#endif

    QObject::connect(CSDSettings::instance(),
                     &CSDSettings::changed,
                     this,
                     &CSDPlugin::settingsChanged);
}

ExtensionSystem::IPlugin::ShutdownFlag CSDPlugin::aboutToShutdown() {
#ifdef _WIN32
    QCoreApplication::instance()->removeNativeEventFilter(this->m_filter);
#endif
    if (this->m_wrapper) {
        if (QMainWindow *mainWindow = Core::ICore::mainWindow()) {
            auto *wrapperLayout =
                qobject_cast<QVBoxLayout *>(this->m_wrapper->layout());
            if (wrapperLayout && wrapperLayout->count() > 0) {
                QWidget *originalCentralWidget =
                    wrapperLayout->takeAt(wrapperLayout->count() - 1)->widget();
                mainWindow->setCentralWidget(originalCentralWidget);
            }
        }
        delete this->m_wrapper; // also deletes the title bar
        this->m_wrapper = nullptr;
        this->m_titleBar = nullptr;
    }
    return SynchronousShutdown;
}

void CSDPlugin::settingsChanged() {
    this->m_titleBar->setCaptionButtonStyle(
        CSDSettings::captionButtonStyle());
    this->m_titleBar->setColorMode(CSDSettings::titleBarColorMode());
    this->applyTitleBarSettings();
    this->m_titleBar->triggerCaptionRepaint();
#ifdef __APPLE__
    this->applyCornerRadius();
#endif
}

void CSDPlugin::applyTitleBarSettings() {
    if (!this->m_titleBar)
        return;
    this->m_titleBar->setCenterWindowTitle(CSDSettings::centerWindowTitle());
    this->m_titleBar->applyItemVisibility();
    // A "-csd-color" command line argument overrides the persisted setting
    // for this session.
    this->m_titleBar->setCustomTitleBarColor(
        this->m_sessionColor.isValid()
            ? this->m_sessionColor
            : (CSDSettings::useCustomTitleBarColor()
                   ? CSDSettings::customTitleBarColor()
                   : QColor()));
}

#ifdef __APPLE__
void CSDPlugin::applyCornerRadius()
{
    if (QMainWindow *mainWindow = Core::ICore::mainWindow())
        Internal::setWindowCornerRadius(mainWindow,
                                        CSDSettings::windowCornerRadius());
}
#endif

} // namespace CSD::Internal
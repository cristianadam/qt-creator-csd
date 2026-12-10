#pragma once

#include <extensionsystem/iplugin.h>

#include <QColor>

#ifdef _WIN32
#include "win32csd.h"
#elif !defined(__APPLE__)
#include "linuxcsd.h"
#endif

class QMainWindow;
class QWidget;

namespace CSD {

class TitleBar;

namespace Internal {

class CSDPlugin final : public ExtensionSystem::IPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QtCreatorPlugin" FILE "CSDPlugin.json")

public:
    CSDPlugin() noexcept;
    ~CSDPlugin() noexcept override;

    Utils::Result<> initialize(const QStringList &arguments) override;

    void initialize() final;
    ExtensionSystem::IPlugin::ShutdownFlag aboutToShutdown() final;

private:
#ifdef _WIN32
    Win32ClientSideDecorationFilter *m_filter = nullptr;
#elif !defined(__APPLE__)
    LinuxClientSideDecorationFilter *m_filter = nullptr;
#endif
    QWidget *m_wrapper = nullptr;
    TitleBar *m_titleBar = nullptr;
    QColor m_sessionColor; // From "-csd-color"; invalid if not given.

    void settingsChanged();
    void applyTitleBarSettings();
#ifdef __APPLE__
    void applyCornerRadius();
#endif
};

} // namespace Internal
} // namespace CSD
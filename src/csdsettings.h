#pragma once

#include "captionbuttonstyle.h"
#include "titlebaritem.h"

#include <utils/aspects.h>

#include <QColor>

namespace CSD {
namespace Internal {

class CSDSettings : public Utils::AspectContainer
{
    Q_OBJECT
public:
    explicit CSDSettings(QObject *parent = nullptr);
    ~CSDSettings() override;

    static CSDSettings *instance();

    static CaptionButtonStyle captionButtonStyle();

    static TitleBarColorMode titleBarColorMode();

    static bool centerWindowTitle();

    static bool useCustomTitleBarColor();

    static QColor customTitleBarColor();

    // Visibility of the individual title bar items (toggled via the check
    // boxes on the General settings page tree).
    bool isItemVisible(TitleBarItem item);

    //! The aspect backing the given item's visibility; used by the settings
    //! page tree to bind the check boxes.
    Utils::BoolAspect *itemAspect(TitleBarItem item);

#ifdef __APPLE__
    static int windowCornerRadius();
#endif

private:
    friend class CSDSettingsPage;

    Utils::TypedSelectionAspect<CaptionButtonStyle> m_captionButtonStyle{this};

    Utils::TypedSelectionAspect<TitleBarColorMode> m_titleBarColorMode{this};

    Utils::BoolAspect m_centerWindowTitle{this};

    Utils::BoolAspect m_useCustomTitleBarColor{this};

    Utils::ColorAspect m_customTitleBarColor{this};

    Utils::BoolAspect m_showCaptionIcon{this};
    Utils::BoolAspect m_showWindowTitle{this};
    Utils::BoolAspect m_showTargetSelector{this};
    Utils::BoolAspect m_showRunButton{this};
    Utils::BoolAspect m_showDebugButton{this};
    Utils::BoolAspect m_showBuildButton{this};
    Utils::BoolAspect m_showMenuButton{this};
    Utils::BoolAspect m_showModeWelcome{this};
    Utils::BoolAspect m_showModeEdit{this};
    Utils::BoolAspect m_showModeDesign{this};
    Utils::BoolAspect m_showModeDebug{this};
    Utils::BoolAspect m_showModeProfiler{this};
    Utils::BoolAspect m_showModeProjects{this};
    Utils::BoolAspect m_showModeSettings{this};
    Utils::BoolAspect m_showModeHelp{this};

#ifdef __APPLE__
    Utils::IntegerAspect m_windowCornerRadius{this};
#endif
};

} // namespace Internal
} // namespace CSD
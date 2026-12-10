#pragma once

#include <QtGlobal>

#include <functional>

namespace CSD {

// The individual items of the custom title bar that can be shown/hidden via
// the check boxes on the General settings page tree.
enum class TitleBarItem {
    CaptionIcon,
    WindowTitle,
    TargetSelector,
    RunButton,
    DebugButton,
    BuildButton,
    MenuButton,
    ModeWelcome,
    ModeEdit,
    ModeDesign,
    ModeDebug,
    ModeProfiler,
    ModeProjects,
    ModeSettings,
    ModeHelp,
    Count
};

inline uint qHash(TitleBarItem key, uint seed = 0) noexcept
{
    return static_cast<uint>(std::hash<int>{}(static_cast<int>(key))) ^ seed;
}

} // namespace CSD
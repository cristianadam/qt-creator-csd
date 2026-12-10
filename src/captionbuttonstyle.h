#pragma once

#include <type_traits>

namespace CSD {

enum class CaptionButtonStyle : int { linux = 0, win = 1, mac = 2 };

using CaptionButtonStyleType = std::underlying_type_t<CaptionButtonStyle>;

enum class TitleBarColorMode : int { Auto = 0, Light = 1, Dark = 2 };

using TitleBarColorModeType = std::underlying_type_t<TitleBarColorMode>;

} // namespace CSD

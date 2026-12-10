#pragma once

#include "captionbuttonstyle.h"
#include "titlebaritem.h"

#include <utils/theme/theme.h>

#include <QColor>
#include <QIcon>
#include <QStringView>
#include <QWidget>

#include <array>
#include <optional>
#include <QList>

class QHBoxLayout;
class QLayout;
class QMenuBar;

#include <QLabel>
#include <QPainter>
#include <QFontMetricsF>

namespace CSD {

class TargetSelector;
class TitleBarButton;

class TitleBar : public QWidget {
    Q_OBJECT
    Q_PROPERTY(bool active READ isActive WRITE setActive)
    Q_PROPERTY(bool maximized READ isMaximized WRITE setMaximized)

private:
#ifdef _WIN32
    std::optional<QColor> readDWMColorizationColor();
#endif
    bool m_active = false;
    bool m_maximized = false;
    TitleBarColorMode m_colorMode = TitleBarColorMode::Auto;
    QColor m_customTitleBarColor; // invalid = no custom override
    QColor m_activeColor;
    QColor m_hoverColor =
        Utils::creatorColor(Utils::Theme::FancyToolButtonHoverColor);
    QHBoxLayout *m_horizontalLayout;
    QMenuBar *m_menuBar;
    QWidget *m_leftMargin;
    QLabel *m_titleLabel;
    TargetSelector *m_targetSelector = nullptr;
    QWidget *m_targetSelectorSpacing = nullptr;
    CaptionButtonStyle m_captionButtonStyle;
    TitleBarButton *m_buttonCaptionIcon;
    TitleBarButton *m_buttonRun;
    TitleBarButton *m_buttonDebug;
    TitleBarButton *m_buttonBuild;
    QList<QWidget *> m_separatorLines;
    QWidget *m_toolSeparator = nullptr;   // between the tool and mode buttons
    QWidget *m_menuSeparator = nullptr;   // before the hamburger menu button
    TitleBarButton *m_buttonModeWelcome;
    TitleBarButton *m_buttonModeEdit;
    TitleBarButton *m_buttonModeDesign;
    TitleBarButton *m_buttonModeDebug;
    TitleBarButton *m_buttonModeProfiler;
    TitleBarButton *m_buttonModeSettings;
    TitleBarButton *m_buttonModeProjects;
    TitleBarButton *m_buttonModeHelp;
    TitleBarButton *m_buttonMenu;
    TitleBarButton *m_buttonMinimize;
    TitleBarButton *m_buttonMaximizeRestore;
    TitleBarButton *m_buttonClose;

    struct TintedButton {
        TitleBarButton *button;
        QIcon source;
    };
    QList<TintedButton> m_tintedButtons;

protected:
#if !defined(_WIN32)
    void mousePressEvent(QMouseEvent *event) override;
#endif
    void paintEvent(QPaintEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

public:
    explicit TitleBar(CaptionButtonStyle captionButtonStyle,
                      TitleBarColorMode colorMode = TitleBarColorMode::Auto,
                      const QIcon &captionIcon = QIcon(),
                      QWidget *parent = nullptr);
    ~TitleBar() override;

    bool isActive() const;
    void setActive(bool active);
    bool isMaximized() const;
    void setMaximized(bool maximized);
    void setMinimizable(bool on);
    void setMaximizable(bool on);
    QColor activeColor();
    void setActiveColor(const QColor &activeColor);
    QColor hoverColor() const;
    void setHoverColor(QColor hoverColor);
    CaptionButtonStyle captionButtonStyle() const;
    void setCaptionButtonStyle(CaptionButtonStyle captionButtonStyle);
    TitleBarColorMode colorMode() const;
    void setColorMode(TitleBarColorMode colorMode);
    void setCustomTitleBarColor(const QColor &color);
    void onWindowStateChange(Qt::WindowStates state);
    bool hovered() const;

    bool isCaptionButtonHovered() const;
    void triggerCaptionRepaint();
    void setCenterWindowTitle(bool center);
    //! Shows/hides the individual title bar items according to the
    //! General settings page (CSDSettings visibility aspects).
    void applyItemVisibility();

signals:
    void minimizeClicked();
    void maximizeRestoreClicked();
    void closeClicked();

private:
    void resetModeButtonStates();
    void setBarIcon(TitleBarButton *button, const QIcon &icon);
    void showApplicationMenu();
    void applyIconColors();
    void updateBarColors();
    void placeCaptionButtons();
    void updateWindowTitle();
    QColor resolvedActiveColor() const;
    QColor resolvedInactiveColor() const;
    QColor titleTextColor(bool active) const;
    QColor iconColor() const;
    QColor separatorColor() const;
    bool isDarkMode() const;
};

namespace Internal {

std::array<QStringView, 3> captionIconPathsForState(bool active,
                                                    bool maximized,
                                                    bool hovered,
                                                    bool pressed,
                                                    CaptionButtonStyle style);

}

} // namespace CSD

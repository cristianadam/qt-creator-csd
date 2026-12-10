#pragma once

#include <QColor>
#include <QPointer>
#include <QWidget>

#include <utils/id.h>

class QLabel;
class QPushButton;
class QAbstractAnimation;

namespace ProjectExplorer {
class Project;
class Target;
}

namespace CSD {

// Title bar widget showing the active target (kit); clicking opens a menu to switch
// target / build / run configuration. A status circle reflects the run device's state.
class TargetSelector : public QWidget {
    Q_OBJECT
    Q_PROPERTY(double fader READ fader WRITE setFader)

public:
    explicit TargetSelector(QWidget *parent = nullptr);

    // Called by the title bar when its colors change.
    void updateColors(const QColor &textColor, const QColor &hoverColor);

    double fader() const { return this->m_fader; }
    void setFader(double value);

private:
    void refresh();
    void updateDeviceIndicator();
    void showTargetMenu();
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

    QPushButton *m_button = nullptr;
    QLabel *m_deviceIndicator = nullptr;
    ProjectExplorer::Project *m_project = nullptr;
    Utils::Id m_deviceId;
    QColor m_hoverColor;
    bool m_hovered = false;
    double m_fader = 0.0;
    QPointer<QAbstractAnimation> m_faderAnimation;
};

} // namespace CSD
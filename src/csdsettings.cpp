#include "csdsettings.h"

#include "csdtr.h"

#include <coreplugin/dialogs/ioptionspage.h>
#include <utils/filepath.h>
#include <utils/id.h>
#include <utils/layoutbuilder.h>
#include <utils/theme/theme.h>
#include <utils/treemodel.h>

#include <QHeaderView>
#include <QLabel>
#include <QTreeView>
#include <QVBoxLayout>

#include <cstring>

using namespace Layouting;

namespace CSD {

namespace {

const Utils::Id CSD_SETTINGS_CATEGORY{"CSD"};
const Utils::Id CSD_SETTINGS_PAGE_ID{"CSD.Settings"};

// --- Title bar item visibility tree (second column of the General page) ---

// A leaf row bound to a BoolAspect: the check box reflects (and toggles) the
// aspect's value.
class CheckableItem : public Utils::TreeItem
{
public:
    CheckableItem(const QString &name, Utils::BoolAspect *aspect)
        : m_name(name), m_aspect(aspect)
    {
    }

    QVariant data(int column, int role) const override
    {
        if (role == Qt::DisplayRole)
            return m_name;
        if (role == Qt::CheckStateRole)
            return m_aspect->volatileValue() ? Qt::Checked : Qt::Unchecked;
        return {};
    }

    Qt::ItemFlags flags(int column) const override
    {
        return Qt::ItemIsEnabled | Qt::ItemIsUserCheckable
               | Qt::ItemIsSelectable;
    }

    bool setData(int column, const QVariant &value, int role) override
    {
        if (role == Qt::CheckStateRole && column == 0) {
            // Volatile (GUI) value: the options dialog commits it on Apply and
            // restores it on Cancel; setting the value directly would not persist.
            m_aspect->setVolatileValue(value.toInt() == Qt::Checked);
            return true;
        }
        return false;
    }

    void setChecked(bool checked)
    {
        m_aspect->setVolatileValue(checked);
    }

private:
    QString m_name;
    Utils::BoolAspect *m_aspect;
};

// A group row: its check state is derived from the children (tri-state) and
// toggling it checks / unchecks all of them.
class GroupItem : public Utils::TreeItem
{
public:
    explicit GroupItem(const QString &name) : m_name(name) {}

    void addItem(CheckableItem *item)
    {
        appendChild(item);
        m_items.append(item);
    }

    QVariant data(int column, int role) const override
    {
        if (role == Qt::DisplayRole)
            return m_name;
        if (role == Qt::CheckStateRole)
            return checkState();
        return {};
    }

    Qt::ItemFlags flags(int column) const override
    {
        return Qt::ItemIsEnabled | Qt::ItemIsUserCheckable
               | Qt::ItemIsSelectable;
    }

    bool setData(int column, const QVariant &value, int role) override
    {
        if (role == Qt::CheckStateRole && column == 0) {
            const Qt::CheckState state = static_cast<Qt::CheckState>(value.toInt());
            const bool checked = state != Qt::Unchecked;
            for (CheckableItem *item : std::as_const(m_items))
                item->setChecked(checked);
            return true;
        }
        return false;
    }

    Qt::CheckState checkState() const
    {
        int checked = 0;
        for (CheckableItem *item : std::as_const(m_items)) {
            if (item->data(0, Qt::CheckStateRole).toInt() == Qt::Checked)
                ++checked;
        }
        if (checked == 0)
            return Qt::Unchecked;
        if (checked == m_items.size())
            return Qt::Checked;
        return Qt::PartiallyChecked;
    }

private:
    QString m_name;
    QList<CheckableItem *> m_items;
};

class TitleBarItemsWidget : public QWidget
{
public:
    TitleBarItemsWidget()
    {
        auto *view = new QTreeView(this);
        m_model = new Utils::TreeModel<>(view);
        m_model->setHeader({Tr::tr("Item")});
        view->setModel(m_model);
        view->setUniformRowHeights(true);
        view->setRootIsDecorated(true);
        view->setSelectionMode(QAbstractItemView::NoSelection);
        view->header()->setSectionResizeMode(0, QHeaderView::Stretch);

        auto *title = new QLabel(Tr::tr("Title bar items"), this);

        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(title);
        layout->addWidget(view);
        setMinimumWidth(260);

        fillModel();

        // Keep the tree in sync when an aspect's volatile value changes from
        // elsewhere (e.g. the options dialog's Cancel restoring previous values).
        for (int i = 0; i < int(TitleBarItem::Count); ++i) {
            const TitleBarItem item = TitleBarItem(i);
            Utils::BoolAspect *aspect = Internal::CSDSettings::instance()->itemAspect(item);
            if (aspect)
                connect(aspect, &Utils::BaseAspect::volatileValueChanged, this,
                        [this, item] {
                    CheckableItem *leaf = m_leaves.value(item);
                    if (!leaf)
                        return;
                    leaf->update();
                    if (GroupItem *group = m_groupOfLeaf.value(leaf))
                        group->update();
                });
        }
    }

private:
    void fillModel()
    {
        Internal::CSDSettings *settings = Internal::CSDSettings::instance();

        auto addGroup = [this](const QString &name) {
            auto *group = new GroupItem(name);
            m_model->rootItem()->appendChild(group);
            return group;
        };
        auto addToGroup = [this, settings](GroupItem *group, TitleBarItem item,
                                 const QString &name) {
            Utils::BoolAspect *aspect = settings->itemAspect(item);
            if (!aspect)
                return;
            auto *leaf = new CheckableItem(name, aspect);
            group->addItem(leaf);
            m_leaves.insert(item, leaf);
            m_groupOfLeaf.insert(leaf, group);
        };

        GroupItem *titleGroup = addGroup(Tr::tr("Title"));
        addToGroup(titleGroup, TitleBarItem::CaptionIcon,
                   Tr::tr("Application icon"));
        addToGroup(titleGroup, TitleBarItem::WindowTitle,
                   Tr::tr("Window title"));
        addToGroup(titleGroup, TitleBarItem::TargetSelector,
                   Tr::tr("Current target selector"));

        GroupItem *buttonGroup = addGroup(Tr::tr("Buttons"));
        addToGroup(buttonGroup, TitleBarItem::RunButton, Tr::tr("Run button"));
        addToGroup(buttonGroup, TitleBarItem::DebugButton,
                   Tr::tr("Debug button"));
        addToGroup(buttonGroup, TitleBarItem::BuildButton,
                   Tr::tr("Build button"));
        addToGroup(buttonGroup, TitleBarItem::MenuButton,
                   Tr::tr("Menu (hamburger) button"));

        GroupItem *modeGroup = addGroup(Tr::tr("Modes"));
        addToGroup(modeGroup, TitleBarItem::ModeWelcome,
                   Tr::tr("Welcome mode"));
        addToGroup(modeGroup, TitleBarItem::ModeEdit, Tr::tr("Edit mode"));
        addToGroup(modeGroup, TitleBarItem::ModeDesign,
                   Tr::tr("Design mode"));
        addToGroup(modeGroup, TitleBarItem::ModeDebug,
                   Tr::tr("Debug mode"));
        addToGroup(modeGroup, TitleBarItem::ModeProfiler,
                   Tr::tr("Profiler mode"));
        addToGroup(modeGroup, TitleBarItem::ModeProjects,
                   Tr::tr("Projects mode"));
        addToGroup(modeGroup, TitleBarItem::ModeSettings,
                   Tr::tr("Preferences mode"));
        addToGroup(modeGroup, TitleBarItem::ModeHelp, Tr::tr("Help mode"));

        m_model->rootItem()->expand();
    }

    Utils::TreeModel<> *m_model = nullptr;
    QHash<TitleBarItem, CheckableItem *> m_leaves;
    QHash<CheckableItem *, GroupItem *> m_groupOfLeaf;
};

} // namespace

namespace Internal {

CSDSettings::CSDSettings(QObject *parent)
    : Utils::AspectContainer(parent ? qobject_cast<Utils::AspectContainer *>(parent)
                                    : nullptr)
{
    setSettingsGroup("CSDPlugin");

    m_captionButtonStyle.setSettingsKey("CaptionButtonStyle");
    m_captionButtonStyle.setLabelText(Tr::tr("Caption button style:"));
#ifdef __APPLE__
    m_captionButtonStyle.setDefaultValue(CaptionButtonStyle::mac);
#else
    m_captionButtonStyle.setDefaultValue(CaptionButtonStyle::custom);
#endif
    m_captionButtonStyle.setDisplayStyle(
        Utils::SelectionAspect::DisplayStyle::ComboBox);
    m_captionButtonStyle.addOption(
        {Tr::tr("Linux"), {}, int(CaptionButtonStyle::linux)});
    m_captionButtonStyle.addOption(
        {Tr::tr("Windows"), {}, int(CaptionButtonStyle::win)});
    m_captionButtonStyle.addOption(
        {Tr::tr("Mac"), {}, int(CaptionButtonStyle::mac)});

    m_titleBarColorMode.setSettingsKey("TitleBarColorMode");
    m_titleBarColorMode.setLabelText(Tr::tr("Title bar color:"));
    m_titleBarColorMode.setDefaultValue(TitleBarColorMode::Auto);
    m_titleBarColorMode.setDisplayStyle(
        Utils::SelectionAspect::DisplayStyle::ComboBox);
    m_titleBarColorMode.addOption(
        {Tr::tr("Auto"),
         Tr::tr("Follow the system color scheme"),
         int(TitleBarColorMode::Auto)});
    m_titleBarColorMode.addOption(
        {Tr::tr("Light"), {}, int(TitleBarColorMode::Light)});
    m_titleBarColorMode.addOption(
        {Tr::tr("Dark"), {}, int(TitleBarColorMode::Dark)});

    m_centerWindowTitle.setSettingsKey("CenterWindowTitle");
    m_centerWindowTitle.setLabel(Tr::tr("Center window title"));
    m_centerWindowTitle.setLabelPlacement(Utils::BoolAspect::LabelPlacement::AtCheckBox);
    m_centerWindowTitle.setDefaultValue(false);

    m_useCustomTitleBarColor.setSettingsKey("UseCustomTitleBarColor");
    m_useCustomTitleBarColor.setLabel(Tr::tr("Use custom title bar color"));
    m_useCustomTitleBarColor.setLabelPlacement(
        Utils::BoolAspect::LabelPlacement::AtCheckBox);
    m_useCustomTitleBarColor.setDefaultValue(false);

    m_customTitleBarColor.setSettingsKey("CustomTitleBarColor");
    m_customTitleBarColor.setLabelText(Tr::tr("Title bar color:"));
    m_customTitleBarColor.setDefaultValue(Utils::creatorColor(
        Utils::Theme::PaletteWindow));
    m_customTitleBarColor.setToolTip(
        Tr::tr("Used when \"Use custom title bar color\" is enabled."));

    // Per-item title bar visibility; managed by the title bar items tree in
    // the second column of this page (the aspects are not rendered as rows).
    auto setupVisibilityAspect = [this](Utils::BoolAspect *aspect,
                                        const char *key, const QString &label) {
        aspect->setSettingsKey(Utils::Key(key, std::strlen(key)));
        aspect->setLabel(label);
        aspect->setDefaultValue(true);
    };
    setupVisibilityAspect(&m_showCaptionIcon, "ShowCaptionIcon",
                          Tr::tr("Application icon"));
    setupVisibilityAspect(&m_showWindowTitle, "ShowWindowTitle",
                          Tr::tr("Window title"));
    setupVisibilityAspect(&m_showTargetSelector, "ShowTargetSelector",
                          Tr::tr("Current target selector"));
    setupVisibilityAspect(&m_showRunButton, "ShowRunButton",
                          Tr::tr("Run button"));
    setupVisibilityAspect(&m_showDebugButton, "ShowDebugButton",
                          Tr::tr("Debug button"));
    setupVisibilityAspect(&m_showBuildButton, "ShowBuildButton",
                          Tr::tr("Build button"));
    setupVisibilityAspect(&m_showMenuButton, "ShowMenuButton",
                          Tr::tr("Menu (hamburger) button"));
    setupVisibilityAspect(&m_showModeWelcome, "ShowModeWelcome",
                          Tr::tr("Welcome mode"));
    setupVisibilityAspect(&m_showModeEdit, "ShowModeEdit",
                          Tr::tr("Edit mode"));
    setupVisibilityAspect(&m_showModeDesign, "ShowModeDesign",
                          Tr::tr("Design mode"));
    setupVisibilityAspect(&m_showModeDebug, "ShowModeDebug",
                          Tr::tr("Debug mode"));
    setupVisibilityAspect(&m_showModeProfiler, "ShowModeProfiler",
                          Tr::tr("Profiler mode"));
    setupVisibilityAspect(&m_showModeProjects, "ShowModeProjects",
                          Tr::tr("Projects mode"));
    setupVisibilityAspect(&m_showModeSettings, "ShowModeSettings",
                          Tr::tr("Preferences mode"));
    setupVisibilityAspect(&m_showModeHelp, "ShowModeHelp",
                          Tr::tr("Help mode"));

#ifdef __APPLE__
    m_windowCornerRadius.setSettingsKey("WindowCornerRadius");
    m_windowCornerRadius.setLabel(Tr::tr("Window corner radius:"));
    m_windowCornerRadius.setDefaultValue(10);
    m_windowCornerRadius.setRange(0, 30);
    m_windowCornerRadius.setSpecialValueText(Tr::tr("Square corners"));
#endif

    setAutoApply(false);
    readSettings();

    setLayouter([this] {
        // Two columns: the general settings on the left, the title bar items
        // visibility tree on the right.
        return Row {
            Column {
                Row { m_captionButtonStyle, st },
                Row { m_centerWindowTitle, st },
                Row { m_useCustomTitleBarColor, st },
                Row { m_customTitleBarColor, st },
#ifdef __APPLE__
                Row { m_windowCornerRadius, st },
#endif
                st,
            },
            Column {
                new TitleBarItemsWidget,
                st,
            },
        };
    });
}

CSDSettings::~CSDSettings() = default;

CSDSettings *CSDSettings::instance()
{
    static CSDSettings instance;
    return &instance;
}

CaptionButtonStyle CSDSettings::captionButtonStyle()
{
    return instance()->m_captionButtonStyle();
}

TitleBarColorMode CSDSettings::titleBarColorMode()
{
    return instance()->m_titleBarColorMode();
}

bool CSDSettings::centerWindowTitle()
{
    return instance()->m_centerWindowTitle();
}

bool CSDSettings::useCustomTitleBarColor()
{
    return instance()->m_useCustomTitleBarColor();
}

QColor CSDSettings::customTitleBarColor()
{
    return instance()->m_customTitleBarColor();
}

Utils::BoolAspect *CSDSettings::itemAspect(TitleBarItem item)
{
    switch (item) {
    case TitleBarItem::CaptionIcon:
        return &m_showCaptionIcon;
    case TitleBarItem::WindowTitle:
        return &m_showWindowTitle;
    case TitleBarItem::TargetSelector:
        return &m_showTargetSelector;
    case TitleBarItem::RunButton:
        return &m_showRunButton;
    case TitleBarItem::DebugButton:
        return &m_showDebugButton;
    case TitleBarItem::BuildButton:
        return &m_showBuildButton;
    case TitleBarItem::MenuButton:
        return &m_showMenuButton;
    case TitleBarItem::ModeWelcome:
        return &m_showModeWelcome;
    case TitleBarItem::ModeEdit:
        return &m_showModeEdit;
    case TitleBarItem::ModeDesign:
        return &m_showModeDesign;
    case TitleBarItem::ModeDebug:
        return &m_showModeDebug;
    case TitleBarItem::ModeProfiler:
        return &m_showModeProfiler;
    case TitleBarItem::ModeProjects:
        return &m_showModeProjects;
    case TitleBarItem::ModeSettings:
        return &m_showModeSettings;
    case TitleBarItem::ModeHelp:
        return &m_showModeHelp;
    case TitleBarItem::Count:
        break;
    }
    return nullptr;
}

bool CSDSettings::isItemVisible(TitleBarItem item)
{
    const Utils::BoolAspect *aspect = itemAspect(item);
    return aspect ? aspect->value() : true;
}

#ifdef __APPLE__
int CSDSettings::windowCornerRadius()
{
    return int(instance()->m_windowCornerRadius());
}
#endif

class CSDSettingsPage : public Core::IOptionsPage
{
public:
    CSDSettingsPage()
    {
        Core::IOptionsPage::registerCategory(
            CSD_SETTINGS_CATEGORY,
            Tr::tr("CSD"),
            Utils::FilePath::fromUserInput(":/resources/csd.png"));
        setId(CSD_SETTINGS_PAGE_ID);
        setDisplayName(Tr::tr("General"));
        setCategory(CSD_SETTINGS_CATEGORY);
        setSettingsProvider([] { return CSDSettings::instance(); });
    }
};

static const CSDSettingsPage csdSettingsPage;
} // namespace Internal
} // namespace CSD
// 查看页的装配树：把 AssemblyState 提供给 QML 和三维视图，另管展开、搜索和行模型。只在界面线程里使用。
// 方法和角色里的节点都是 LoadedModel::nodes 的序号，方法收到无效的序号（例如 -1）时忽略。
#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

#include <QAbstractItemModel>
#include <QByteArray>
#include <QColor>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

#include "app/assembly_state.h"
#include "app/library_list_models.h"
#include "app/step_document.h"

struct AssemblyRow {
    enum Role {
        NodeIndexRole = Qt::UserRole + 1,
        NameRole,
        UnnamedRole,
        OccurrenceRole,
        DepthRole,
        IsAssemblyRole,
        ExpandedRole,
        SwatchColorRole,
        HiddenRole,
        SelectedRole,
        IsTransparentRole,
        MatchStartRole,
        MatchLengthRole,
    };

    qint64 key = 0; // 节点序号
    QString name;   // 没有名称的已换成“未命名零件”或“未命名装配”
    bool unnamed = false;
    int occurrence = 0; // 顶层为 0，表示不显示
    int depth = 0;      // 顶层是 0
    bool isAssembly = false;
    bool expanded = false;
    QColor swatchColor = Qt::transparent; // 零件行的色块；子装配没有色块，是透明的
    bool hidden = false;
    bool selected = false; // 自己在选中集合里
    bool isTransparent = false; // 只有零件行会是 true
    int matchStart = 0;
    int matchLength = 0; // 没有匹配时为 0

    bool operator==(const AssemblyRow& other) const;
    QVariant value(int role) const;
    static QHash<int, QByteArray> roleNames();
};

class AssemblyTree : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(StepDocument* document READ document WRITE setDocument NOTIFY documentChanged)
    // 色块用文件里的颜色；为 false 时一律用调色板。与视图的同名属性绑到同一个设置
    Q_PROPERTY(bool useFileColors READ useFileColors WRITE setUseFileColors NOTIFY useFileColorsChanged)
    Q_PROPERTY(QAbstractItemModel* rows READ rows CONSTANT) // 当前可见的行，先序
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchTextChanged)
    Q_PROPERTY(int matchCount READ matchCount NOTIFY stateChanged) // 没有在搜索时为 0
    Q_PROPERTY(int instanceCount READ instanceCount NOTIFY stateChanged)
    Q_PROPERTY(int hiddenCount READ hiddenCount NOTIFY stateChanged)
    Q_PROPERTY(int shownCount READ shownCount NOTIFY stateChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY stateChanged)
    // 只选了一个节点（零件实例或子装配）时是它的名称，否则是“N 个零件”；没有选中时为空
    Q_PROPERTY(QString selectionLabel READ selectionLabel NOTIFY stateChanged)
    // 只选了一个节点时是它的序号，否则为 0。0 表示不显示
    Q_PROPERTY(int selectionOccurrence READ selectionOccurrence NOTIFY stateChanged)
    // 算选中的实例全部已隐藏；没有选中时为 false
    Q_PROPERTY(bool selectionAllHidden READ selectionAllHidden NOTIFY stateChanged)
    // 算选中的实例全部透明；没有选中时为 false
    Q_PROPERTY(bool selectionAllTransparent READ selectionAllTransparent NOTIFY stateChanged)
    Q_PROPERTY(bool isolating READ isolating NOTIFY stateChanged)
    Q_PROPERTY(QString isolateLabel READ isolateLabel NOTIFY stateChanged) // 没有孤立时为空
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY stateChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY stateChanged)

public:
    explicit AssemblyTree(QObject* parent = nullptr);

    StepDocument* document() const { return m_document; }
    void setDocument(StepDocument* document);
    bool useFileColors() const { return m_useFileColors; }
    void setUseFileColors(bool use);
    QAbstractItemModel* rows() { return &m_rows; }
    QString searchText() const { return m_searchText; }
    void setSearchText(const QString& text); // 首尾的空白不参与匹配
    int matchCount() const { return m_matchCount; }
    int instanceCount() const { return m_state.instanceCount(); }
    int hiddenCount() const { return m_state.hiddenCount(); }
    int shownCount() const { return instanceCount() - hiddenCount(); }
    bool hasSelection() const { return m_state.hasSelection(); }
    QString selectionLabel() const;
    int selectionOccurrence() const;
    bool selectionAllHidden() const { return hasSelection() && m_state.selectedShownCount() == 0; }
    bool selectionAllTransparent() const
    {
        return hasSelection()
            && m_state.selectedTransparentCount() == m_state.selectedShownCount() + m_state.selectedHiddenCount();
    }
    bool isolating() const { return m_state.isIsolating(); }
    QString isolateLabel() const { return QString::fromStdString(m_state.isolateLabel()); }
    bool canUndo() const { return m_state.canUndo(); }
    bool canRedo() const { return m_state.canRedo(); }

    Q_INVOKABLE void toggleExpanded(int node); // 搜索时上级一律展开，这时忽略
    Q_INVOKABLE void select(int node, bool toggle); // toggle：按着 Ctrl
    Q_INVOKABLE void clearSelection();
    // 展开它的各级上级，并请求滚动到它；搜索时不动展开状态，它不在搜索结果里就不滚动
    Q_INVOKABLE void reveal(int node);
    Q_INVOKABLE bool isSelected(int node) const { return m_state.isSelected(node); } // 自己或某一级上级在选中集合里
    // 选中的节点（子装配包括它下面的全部）是哪些零件，不重复，按树上的先后。返回 LoadedModel::parts 的序号
    Q_INVOKABLE QList<int> selectedParts() const;
    Q_INVOKABLE void setHidden(int node, bool hidden);
    Q_INVOKABLE void setSelectionHidden(bool hidden);
    Q_INVOKABLE void setSelectionTransparent(bool transparent);
    Q_INVOKABLE void isolateSelection();
    Q_INVOKABLE void exitIsolate();
    Q_INVOKABLE void showAll();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    // 以下给三维视图用。part 和 instance 必须是当前模型里的
    std::shared_ptr<const InstanceDisplay> display() const { return m_display; } // 没有模型时为空
    int nodeForInstance(std::size_t part, std::size_t instance) const;
    // 算作选中的实例只有这一个：直接选中它，或者选中了只含它一个实例的子装配
    bool isOnlySelection(std::size_t part, std::size_t instance) const
    {
        return m_state.selectedShownCount() + m_state.selectedHiddenCount() == 1
            && isSelected(nodeForInstance(part, instance));
    }
    QString instanceLabel(std::size_t part, std::size_t instance) const; // 与树上那一行相同，例如“名称<2>”
    struct InstanceIndex {
        std::size_t part = 0;
        std::size_t instance = 0;
    };
    // 选中集合里恰好只有一个节点、它是零件实例且没有隐藏时返回它，否则为空
    std::optional<InstanceIndex> onlySelectedInstance() const;
    // 在模型上点选：另外展开它的各级上级，并请求滚动到它
    void selectInstance(std::size_t part, std::size_t instance, bool toggle);
    void setInstanceHidden(std::size_t part, std::size_t instance, bool hidden);

signals:
    void documentChanged();
    void useFileColorsChanged();
    void searchTextChanged();
    void stateChanged();
    void displayChanged();
    // 要树滚动到这一行。selected 为 false：这一下之后它不在选中集合里，例如按着 Ctrl（手机上是长按）把它取消掉
    void revealRequested(int row, bool selected);

private:
    void reset();        // 模型换了或关了
    void publishState(); // m_state 变化后更新显示状态和各行，并通知
    void refreshSwatches();
    void refreshRows();
    int rowOf(int node) const; // 不可见时为 -1
    bool expandParents(int node); // 没有在搜索时才展开。返回 true 表示展开状态变了，之后要 refreshRows()

    QPointer<StepDocument> m_document;
    bool m_useFileColors = true;
    AssemblyState m_state;
    std::shared_ptr<const InstanceDisplay> m_display;

    QList<AssemblyRow> m_nodeRows;  // 各节点的行里不随选择、隐藏、透明、展开和搜索变化的内容
    std::vector<char> m_isExpanded; // 按节点
    QString m_searchText;
    int m_matchCount = 0;
    std::vector<int> m_rowNodes; // 各行的节点，递增
    RecordListModel<AssemblyRow> m_rows;
};

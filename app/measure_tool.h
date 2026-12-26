// 测量：管理所选对象，调用 core/measurement.h 计算，把结果变成面板的行和模型上的标记。只在界面线程里使用。
// 它不认识三维视图：视图把点选结果和相机交给它，再从它取要变色的面。
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include <QAbstractItemModel>
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QString>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

#include "app/assembly_tree.h"
#include "app/library_list_models.h"
#include "app/step_document.h"
#include "app/viewport_camera.h"
#include "core/measurement.h"

// 以下五种记录是 MeasureTool 各个模型的行。每个 value() 分支对应的角色名见 roleNames()，与成员同名

// 面板上所选对象的一行
struct MeasurePickRow {
    enum Role { NumberRole = Qt::UserRole + 1, KindNameRole, PartNameRole };

    qint64 key = 0;   // 角色 number：序号，1 或 2
    QString kindName; // 种类的叫法，例如“圆柱面”
    QString partName; // 所在的零件实例，与装配树上显示的相同，例如“名称<2>”

    bool operator==(const MeasurePickRow& other) const;
    QVariant value(int role) const;
    static QHash<int, QByteArray> roleNames();
};

// 面板上结果的一行
struct MeasureResultRow {
    enum Role {
        SeparatorRole = Qt::UserRole + 1,
        LabelRole,
        ValueTextRole,
        UnitRole,
        PrimaryRole,
        DirectionRole,
    };

    qint64 key = 0;
    bool separator = false; // 是一条分隔线，其他角色都不用
    QString label;          // 例如“中心距”“ΔX”“① 直径”
    QString valueText;      // 已经格式化，近似值带“≈ ”
    QString unit;           // “mm”或“°”
    bool primary = false;   // 主要结果，字号大一些；最多一行，总是第一行
    int direction = 0;      // 方向色块，MeasureTool::Direction

    bool operator==(const MeasureResultRow& other) const;
    QVariant value(int role) const;
    static QHash<int, QByteArray> roleNames();
};

// 视图上的一条折线。已经裁到视图范围附近；一条边穿出视图又回来时是几条记录。画的次序就是行的次序
struct MeasureStroke {
    enum Role { KindRole = Qt::UserRole + 1, PointsRole };

    qint64 key = 0;
    int kind = 0;          // MeasureTool::StrokeKind，决定颜色、线宽和线型
    QList<QPointF> points; // 视图像素坐标，至少两个点

    bool operator==(const MeasureStroke& other) const;
    QVariant value(int role) const;
    static QHash<int, QByteArray> roleNames();
};

// 视图上的一个圆点：所选和悬停的顶点、尺寸线的两端
struct MeasureDot {
    enum Role { CenterXRole = Qt::UserRole + 1, CenterYRole, HoveredRole };

    qint64 key = 0;
    QPointF center; // 角色 centerX、centerY：圆心，视图像素坐标
    bool hovered = false; // 悬停的顶点，还没有选中

    bool operator==(const MeasureDot& other) const;
    QVariant value(int role) const;
    static QHash<int, QByteArray> roleNames();
};

// 视图上的一个序号或数值标签
struct MeasureLabel {
    enum Role { KindRole = Qt::UserRole + 1, AnchorXRole, AnchorYRole, TextRole };

    qint64 key = 0;
    int kind = 0; // MeasureTool::LabelKind，决定样式和对齐
    // 角色 anchorX、anchorY，视图像素坐标，偏移已经算在内。OwnValueLabel 是标签左边缘的中点，其余是标签的中心
    QPointF anchor;
    QString text;

    bool operator==(const MeasureLabel& other) const;
    QVariant value(int role) const;
    static QHash<int, QByteArray> roleNames();
};

// 三维视图里要变色的一个面
struct FaceHighlight {
    std::size_t part = 0;     // LoadedModel::parts 的序号
    std::size_t instance = 0; // 该零件 instances 的序号
    std::uint32_t face = 0;   // MeshData::faces 的序号
    float strength = 0.0f;    // 强调色所占的比例

    bool operator==(const FaceHighlight& other) const;
};
constexpr std::size_t kMaxFaceHighlights = 3; // 所选两个，悬停一个

class MeasureTool : public QObject {
    Q_OBJECT
    QML_ELEMENT
    // 换模型或关闭模型时测量自动关闭
    Q_PROPERTY(StepDocument* document READ document WRITE setDocument NOTIFY documentChanged)
    // 零件实例的名称和隐藏状态从这里取，要用同一个 document
    Q_PROPERTY(AssemblyTree* assembly READ assembly WRITE setAssembly NOTIFY assemblyChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged) // 打开和关闭时都清空所选
    // 面板
    Q_PROPERTY(QAbstractItemModel* picks READ picks CONSTANT)     // MeasurePickRow
    Q_PROPERTY(QAbstractItemModel* results READ results CONSTANT) // MeasureResultRow，可能没有行
    Q_PROPERTY(SourceKind sourceKind READ sourceKind NOTIFY measurementChanged)
    Q_PROPERTY(int pickCount READ pickCount NOTIFY measurementChanged) // 所选个数，0 到 2，决定提示文字
    // 量哪一种距离。选过之后到应用关闭前一直保持（换对象、退出测量、换文件都不复位），不写进设置
    Q_PROPERTY(DistanceChoice distanceMode READ distanceMode WRITE setDistanceMode NOTIFY distanceModeChanged)
    Q_PROPERTY(bool hasDistanceModes READ hasDistanceModes NOTIFY measurementChanged) // 当前所选可以三选一
    Q_PROPERTY(QString distanceNote READ distanceNote NOTIFY measurementChanged) // 没有最小距离时的说明，否则为空
    // 视图上的标记，坐标以视图左上角为原点，相机变化时原位更新
    Q_PROPERTY(QAbstractItemModel* strokes READ strokes CONSTANT) // MeasureStroke
    Q_PROPERTY(QAbstractItemModel* dots READ dots CONSTANT)       // MeasureDot
    Q_PROPERTY(QAbstractItemModel* labels READ labels CONSTANT)   // MeasureLabel

public:
    enum SourceKind {
        NoResult,
        ExactGeometry, // 全部是精确几何
        Approximate,   // 有任何一项是近似值
    };
    Q_ENUM(SourceKind)
    // 与内核的 DistanceMode 一一对应
    enum DistanceChoice {
        CenterDistance = int(DistanceMode::Center),
        MinimumDistance = int(DistanceMode::Minimum),
        MaximumDistance = int(DistanceMode::Maximum),
    };
    Q_ENUM(DistanceChoice)
    enum Direction { NoDirection, DirectionX, DirectionY, DirectionZ };
    Q_ENUM(Direction)
    enum StrokeKind {
        HoveredEdge,
        SelectedEdge,
        AxisLine,      // 轴线，点划线
        ExtensionLine, // 延伸线，虚线
        DeltaXLine,    // 三段分量折线
        DeltaYLine,
        DeltaZLine,
        DimensionLine, // 尺寸线
    };
    Q_ENUM(StrokeKind)
    enum LabelKind {
        NumberBadge,   // 所选对象的序号
        OwnValueLabel, // 只选一个时，序号右边的主要结果，例如“Ø 16.000”
        DistanceLabel, // 尺寸线旁边的距离
        DeltaXLabel,   // 三段分量旁边的数值
        DeltaYLabel,
        DeltaZLabel,
    };
    Q_ENUM(LabelKind)

    explicit MeasureTool(QObject* parent = nullptr);

    StepDocument* document() const { return m_document; }
    void setDocument(StepDocument* document);
    AssemblyTree* assembly() const { return m_assembly; }
    void setAssembly(AssemblyTree* assembly);
    bool active() const { return m_active; }
    void setActive(bool active);
    QAbstractItemModel* picks() { return &m_pickRows; }
    QAbstractItemModel* results() { return &m_resultRows; }
    SourceKind sourceKind() const;
    int pickCount() const { return int(m_picks.size()); }
    DistanceChoice distanceMode() const { return DistanceChoice(m_distanceMode); }
    void setDistanceMode(DistanceChoice choice);
    bool hasDistanceModes() const { return m_measurement.hasDistanceModes; }
    QString distanceNote() const;
    QAbstractItemModel* strokes() { return &m_strokes; }
    QAbstractItemModel* dots() { return &m_dots; }
    QAbstractItemModel* labels() { return &m_labels; }

    // 以下给三维视图用。model 是视图当前显示的模型，hit 是在它上面点选的结果。它与这里记的不是同一个时先清空：
    // 模型换了的信号先到视图还是先到这里没有保证

    // 相机、视图大小或模型变化后调用。场景坐标 = 世界坐标 - sceneOrigin
    void setView(const std::shared_ptr<const LoadedModel>& model, const ViewportCamera& camera,
                 const std::array<double, 3>& sceneOrigin);
    void setHover(const std::shared_ptr<const LoadedModel>& model, const std::optional<EntityHit>& hit);
    void click(const std::shared_ptr<const LoadedModel>& model, const std::optional<EntityHit>& hit);
    // 最多 kMaxFaceHighlights 个；model 与这里记的不是同一个时为空
    std::vector<FaceHighlight> faceHighlights(const std::shared_ptr<const LoadedModel>& model) const;

signals:
    void documentChanged();
    void assemblyChanged();
    void activeChanged();
    void measurementChanged();    // 所选对象和结果
    void distanceModeChanged();
    void faceHighlightsChanged(); // 悬停的面、所选的面，变了才发

private:
    void reset(); // 模型换了或关了
    void adoptModel(const std::shared_ptr<const LoadedModel>& model);
    void clear(); // 所选和悬停
    void clearIfPickHidden();
    bool isPicked(const EntityRef& entity) const;
    void refreshMeasurement(); // 所选变化后重算结果、面板的行，并通知
    void refreshHighlights();
    void refreshMarks(); // 所选、悬停或相机变化后重算视图上的标记
    QPointF project(const std::array<double, 3>& worldPoint) const;

    QPointer<StepDocument> m_document;
    QPointer<AssemblyTree> m_assembly;
    std::shared_ptr<const LoadedModel> m_model; // 所选和悬停属于这个模型
    ViewportCamera m_camera;
    std::array<double, 3> m_sceneOrigin = {};

    bool m_active = false; // 为 false 时没有所选和悬停
    std::vector<MeasureTarget> m_picks; // 最多两个
    std::optional<EntityHit> m_hover;
    Measurement m_measurement; // m_picks 的结果；算不出来时 targets 为空
    DistanceMode m_distanceMode = DistanceMode::Center; // clear() 和换模型都不复位
    std::vector<FaceHighlight> m_faceHighlights;

    RecordListModel<MeasurePickRow> m_pickRows;
    RecordListModel<MeasureResultRow> m_resultRows;
    RecordListModel<MeasureStroke> m_strokes;
    RecordListModel<MeasureDot> m_dots;
    RecordListModel<MeasureLabel> m_labels;
};

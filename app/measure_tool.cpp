#include "app/measure_tool.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <QPolygonF>
#include <QRectF>
#include <QVector3D>

namespace {

constexpr float kHoverStrength = 0.45f; // 悬停的面里强调色的比例

// 标记的位置，像素。只管位置，颜色和控件尺寸在 Theme.qml 里；改了序号圆点（直径 18）、
// 数值标签的高度或字号后，这里要跟着看
constexpr QPointF kBadgeOffset(11.0, -11.0);  // 从命中点到序号圆点的中心
constexpr QPointF kOwnValueOffset(14.0, 0.0); // 从序号圆点的中心到主要结果标签的左边缘
constexpr double kLabelSideOffset = 38.0;     // 线段竖直时，数值标签的中心向右让开多少：约半个标签宽
constexpr double kLabelTopOffset = 16.0;      // 线段水平时，向上让开多少：约半个标签高
constexpr double kClipMargin = 8.0; // 折线裁到视图矩形外这么远，线头和斜着的线边不会露出来
constexpr double kMinStrokeSize = 0.5; // 整条折线缩在这么小的范围里时不画

constexpr int kExactDecimals = 3;
constexpr int kApproximateDecimals = 2;
constexpr int kAngleDecimals = 2;

constexpr qint64 kPiecesPerStroke = qint64{1} << 32;

QString KindName(TargetKind kind)
{
    switch (kind) {
    case TargetKind::PlaneFace:
        return QStringLiteral("平面");
    case TargetKind::CylinderFace:
        return QStringLiteral("圆柱面");
    case TargetKind::ConeFace:
        return QStringLiteral("圆锥面");
    case TargetKind::SphereFace:
        return QStringLiteral("球面");
    case TargetKind::TorusFace:
        return QStringLiteral("圆环面");
    case TargetKind::FreeFace:
        return QStringLiteral("曲面");
    case TargetKind::LineEdge:
        return QStringLiteral("直线边");
    case TargetKind::CircleEdge:
        return QStringLiteral("圆边");
    case TargetKind::ArcEdge:
        return QStringLiteral("圆弧边");
    case TargetKind::FreeEdge:
        return QStringLiteral("曲线边");
    case TargetKind::Vertex:
        return QStringLiteral("顶点");
    }
    return {};
}

QString QuantityName(Quantity quantity)
{
    switch (quantity) {
    case Quantity::Distance:
        return QStringLiteral("距离");
    case Quantity::CenterDistance:
        return QStringLiteral("中心距");
    case Quantity::NearestDistance:
        return QStringLiteral("最近距离");
    case Quantity::MinimumDistance:
        return QStringLiteral("最小距离");
    case Quantity::MaximumDistance:
        return QStringLiteral("最大距离");
    case Quantity::DeltaX:
        return QStringLiteral("ΔX");
    case Quantity::DeltaY:
        return QStringLiteral("ΔY");
    case Quantity::DeltaZ:
        return QStringLiteral("ΔZ");
    case Quantity::Angle:
        return QStringLiteral("夹角");
    case Quantity::Diameter:
        return QStringLiteral("直径");
    case Quantity::Radius:
        return QStringLiteral("半径");
    case Quantity::ConeAngle:
        return QStringLiteral("锥角");
    case Quantity::RingDiameter:
        return QStringLiteral("环的直径");
    case Quantity::TubeDiameter:
        return QStringLiteral("管的直径");
    case Quantity::Length:
        return QStringLiteral("长度");
    case Quantity::ArcLength:
        return QStringLiteral("弧长");
    case Quantity::CenterX:
        return QStringLiteral("圆心 X");
    case Quantity::CenterY:
        return QStringLiteral("圆心 Y");
    case Quantity::CenterZ:
        return QStringLiteral("圆心 Z");
    case Quantity::X:
        return QStringLiteral("X");
    case Quantity::Y:
        return QStringLiteral("Y");
    case Quantity::Z:
        return QStringLiteral("Z");
    }
    return {};
}

MeasureTool::Direction DirectionOf(Quantity quantity)
{
    switch (quantity) {
    case Quantity::DeltaX:
    case Quantity::CenterX:
    case Quantity::X:
        return MeasureTool::DirectionX;
    case Quantity::DeltaY:
    case Quantity::CenterY:
    case Quantity::Y:
        return MeasureTool::DirectionY;
    case Quantity::DeltaZ:
    case Quantity::CenterZ:
    case Quantity::Z:
        return MeasureTool::DirectionZ;
    default:
        return MeasureTool::NoDirection;
    }
}

bool IsAngle(Quantity quantity)
{
    return quantity == Quantity::Angle || quantity == Quantity::ConeAngle;
}

// 不带“≈ ”。小数点固定，不随系统区域设置
QString FormatNumber(const MeasuredValue& value)
{
    const int decimals = IsAngle(value.quantity) ? kAngleDecimals
                         : value.isApproximate   ? kApproximateDecimals
                                                 : kExactDecimals;
    QString text = QString::number(value.value, 'f', decimals);
    if (text.startsWith(QLatin1Char('-')) && text.toDouble() == 0.0) {
        text.remove(0, 1); // “-0.000”
    }
    return text;
}

QString FormatValue(const MeasuredValue& value)
{
    return value.isApproximate ? QStringLiteral("≈ ") + FormatNumber(value) : FormatNumber(value);
}

// 顶点的 X、Y、Z 不分主次
bool HasPrimaryValue(const Measurement& measurement)
{
    return !measurement.values.empty() && measurement.values.front().quantity != Quantity::X;
}

std::array<double, 3> TransformToWorld(const std::array<double, 12>& toWorld, const float* point)
{
    std::array<double, 3> world;
    for (int row = 0; row < 3; ++row) {
        const double* m = &toWorld[row * 4];
        world[row] = m[0] * point[0] + m[1] * point[1] + m[2] * point[2] + m[3];
    }
    return world;
}

// 线段 [from, to] 落在 area 内的部分用参数 [begin, end] 表示；完全在外面时返回 false
bool ClipSegment(const QPointF& from, const QPointF& to, const QRectF& area, double& begin, double& end)
{
    begin = 0.0;
    end = 1.0;
    const QPointF step = to - from;
    // 依次是左、右、上、下四条边：speed * t <= room 的一侧在里面
    const double speeds[] = {-step.x(), step.x(), -step.y(), step.y()};
    const double rooms[] = {from.x() - area.left(), area.right() - from.x(), from.y() - area.top(),
                            area.bottom() - from.y()};
    for (int side = 0; side < 4; ++side) {
        if (speeds[side] == 0.0) {
            if (rooms[side] < 0.0) {
                return false;
            }
        } else if (speeds[side] < 0.0) {
            begin = std::max(begin, rooms[side] / speeds[side]);
        } else {
            end = std::min(end, rooms[side] / speeds[side]);
        }
    }
    return begin <= end; // 有 NaN 时也不会通过
}

// 把 points 裁到 area，每一段连续的部分加一条记录。slot 是这条折线固定的位置，各条不同
void AppendStroke(QList<MeasureStroke>& strokes, int slot, MeasureTool::StrokeKind kind,
                  const QList<QPointF>& points, const QRectF& area)
{
    qint64 key = slot * kPiecesPerStroke;
    QList<QPointF> piece;
    const auto finishPiece = [&] {
        const QRectF bounds = QPolygonF(piece).boundingRect();
        if (std::max(bounds.width(), bounds.height()) >= kMinStrokeSize) {
            strokes.append({key++, kind, piece});
        }
        piece.clear();
    };
    for (qsizetype i = 0; i + 1 < points.size(); ++i) {
        const QPointF from = points[i];
        const QPointF to = points[i + 1];
        if (!std::isfinite(from.x()) || !std::isfinite(from.y()) || !std::isfinite(to.x())
            || !std::isfinite(to.y())) {
            finishPiece();
            continue;
        }
        double begin = 0.0;
        double end = 1.0;
        if (!ClipSegment(from, to, area, begin, end)) {
            finishPiece();
            continue;
        }
        if (piece.isEmpty()) {
            piece.append(begin == 0.0 ? from : from + (to - from) * begin);
        }
        piece.append(end == 1.0 ? to : from + (to - from) * end);
        if (end < 1.0) {
            finishPiece();
        }
    }
    finishPiece();
}

// 数值标签的中心：在线段中点旁边垂直于线段让开，偏向右上方
QPointF LabelPosition(const QPointF& from, const QPointF& to)
{
    const QPointF step = to - from;
    const double length = std::hypot(step.x(), step.y());
    QPointF normal(0.0, -1.0); // 线段正对视线时放在上面
    if (length >= kMinStrokeSize) {
        normal = QPointF(step.y(), -step.x()) / length;
        if (normal.x() - normal.y() < 0.0) {
            normal = -normal;
        }
    }
    return (from + to) / 2.0 + QPointF(normal.x() * kLabelSideOffset, normal.y() * kLabelTopOffset);
}

} // namespace

bool MeasurePickRow::operator==(const MeasurePickRow& other) const
{
    return key == other.key && kindName == other.kindName && partName == other.partName;
}

QVariant MeasurePickRow::value(int role) const
{
    switch (role) {
    case NumberRole:
        return int(key);
    case KindNameRole:
        return kindName;
    case PartNameRole:
        return partName;
    }
    return {};
}

QHash<int, QByteArray> MeasurePickRow::roleNames()
{
    return {{NumberRole, "number"}, {KindNameRole, "kindName"}, {PartNameRole, "partName"}};
}

bool MeasureResultRow::operator==(const MeasureResultRow& other) const
{
    return key == other.key && separator == other.separator && label == other.label
        && valueText == other.valueText && unit == other.unit && primary == other.primary
        && direction == other.direction;
}

QVariant MeasureResultRow::value(int role) const
{
    switch (role) {
    case SeparatorRole:
        return separator;
    case LabelRole:
        return label;
    case ValueTextRole:
        return valueText;
    case UnitRole:
        return unit;
    case PrimaryRole:
        return primary;
    case DirectionRole:
        return direction;
    }
    return {};
}

QHash<int, QByteArray> MeasureResultRow::roleNames()
{
    return {{SeparatorRole, "separator"}, {LabelRole, "label"},     {ValueTextRole, "valueText"},
            {UnitRole, "unit"},           {PrimaryRole, "primary"}, {DirectionRole, "direction"}};
}

bool MeasureStroke::operator==(const MeasureStroke& other) const
{
    return key == other.key && kind == other.kind && points == other.points;
}

QVariant MeasureStroke::value(int role) const
{
    switch (role) {
    case KindRole:
        return kind;
    case PointsRole:
        return QVariant::fromValue(points);
    }
    return {};
}

QHash<int, QByteArray> MeasureStroke::roleNames()
{
    return {{KindRole, "kind"}, {PointsRole, "points"}};
}

bool MeasureDot::operator==(const MeasureDot& other) const
{
    return key == other.key && center == other.center && hovered == other.hovered;
}

QVariant MeasureDot::value(int role) const
{
    switch (role) {
    case CenterXRole:
        return center.x();
    case CenterYRole:
        return center.y();
    case HoveredRole:
        return hovered;
    }
    return {};
}

QHash<int, QByteArray> MeasureDot::roleNames()
{
    return {{CenterXRole, "centerX"}, {CenterYRole, "centerY"}, {HoveredRole, "hovered"}};
}

bool MeasureLabel::operator==(const MeasureLabel& other) const
{
    return key == other.key && kind == other.kind && anchor == other.anchor && text == other.text;
}

QVariant MeasureLabel::value(int role) const
{
    switch (role) {
    case KindRole:
        return kind;
    case AnchorXRole:
        return anchor.x();
    case AnchorYRole:
        return anchor.y();
    case TextRole:
        return text;
    }
    return {};
}

QHash<int, QByteArray> MeasureLabel::roleNames()
{
    return {{KindRole, "kind"}, {AnchorXRole, "anchorX"}, {AnchorYRole, "anchorY"}, {TextRole, "text"}};
}

bool FaceHighlight::operator==(const FaceHighlight& other) const
{
    return part == other.part && instance == other.instance && face == other.face
        && strength == other.strength;
}

MeasureTool::MeasureTool(QObject* parent) : QObject(parent) {}

void MeasureTool::setDocument(StepDocument* document)
{
    if (m_document == document) {
        return;
    }
    if (m_document) {
        disconnect(m_document, nullptr, this, nullptr);
    }
    m_document = document;
    if (m_document) {
        connect(m_document, &StepDocument::modelChanged, this, &MeasureTool::reset);
    }
    reset();
    emit documentChanged();
}

void MeasureTool::setAssembly(AssemblyTree* assembly)
{
    if (m_assembly == assembly) {
        return;
    }
    if (m_assembly) {
        disconnect(m_assembly, nullptr, this, nullptr);
    }
    m_assembly = assembly;
    if (m_assembly) {
        connect(m_assembly, &AssemblyTree::displayChanged, this, &MeasureTool::clearIfPickHidden);
    }
    emit assemblyChanged();
}

void MeasureTool::setActive(bool active)
{
    if (m_active != active) {
        m_active = active;
        clear();
        emit activeChanged();
    }
}

MeasureTool::SourceKind MeasureTool::sourceKind() const
{
    const std::vector<MeasuredValue>& values = m_measurement.values;
    if (values.empty()) {
        return NoResult;
    }
    const bool isApproximate = std::any_of(values.begin(), values.end(),
                                           [](const MeasuredValue& value) { return value.isApproximate; });
    return isApproximate ? Approximate : ExactGeometry;
}

void MeasureTool::setDistanceMode(DistanceChoice choice)
{
    const DistanceMode mode = DistanceMode(choice);
    if (m_distanceMode != mode) {
        m_distanceMode = mode;
        emit distanceModeChanged();
        refreshMeasurement();
    }
}

QString MeasureTool::distanceNote() const
{
    // 可以三选一而没有端点，只有一种情况：延伸后的直线、轴线或平面穿过圆、圆弧
    if (m_distanceMode != DistanceMode::Minimum || !m_measurement.hasDistanceModes || m_measurement.span) {
        return {};
    }
    const std::vector<TargetInfo>& targets = m_measurement.targets;
    const bool isFirstRound =
        targets[0].kind == TargetKind::CircleEdge || targets[0].kind == TargetKind::ArcEdge;
    const TargetKind round = targets[isFirstRound ? 0 : 1].kind;
    const TargetKind other = targets[isFirstRound ? 1 : 0].kind;
    const QString basisName = other == TargetKind::LineEdge    ? QStringLiteral("直线")
                              : other == TargetKind::PlaneFace ? QStringLiteral("平面")
                                                               : QStringLiteral("轴线");
    const QString roundName =
        round == TargetKind::ArcEdge ? QStringLiteral("这段圆弧") : QStringLiteral("这个圆");
    return QStringLiteral("延伸后的%1穿过%2，没有最小距离。").arg(basisName, roundName);
}

void MeasureTool::setView(const std::shared_ptr<const LoadedModel>& model, const ViewportCamera& camera,
                          const std::array<double, 3>& sceneOrigin)
{
    adoptModel(model);
    m_camera = camera;
    m_sceneOrigin = sceneOrigin;
    refreshMarks();
}

void MeasureTool::setHover(const std::shared_ptr<const LoadedModel>& model,
                           const std::optional<EntityHit>& hit)
{
    adoptModel(model);
    const std::optional<EntityHit> hover = m_active ? hit : std::nullopt;
    const bool isSame = hover && m_hover ? hover->entity == m_hover->entity : !hover && !m_hover;
    if (isSame) {
        return; // 同一个对象上命中点变了不算，否则鼠标每动一下都要重画
    }
    m_hover = hover;
    refreshHighlights();
    refreshMarks();
}

void MeasureTool::click(const std::shared_ptr<const LoadedModel>& model, const std::optional<EntityHit>& hit)
{
    adoptModel(model);
    if (!m_active || (!hit && m_picks.empty())) {
        return;
    }
    if (!hit) {
        m_picks.clear();
    } else if (isPicked(hit->entity)) {
        m_picks.erase(std::remove_if(m_picks.begin(), m_picks.end(),
                                     [&](const MeasureTarget& pick) { return pick.entity == hit->entity; }),
                      m_picks.end());
    } else {
        if (m_picks.size() == 2) {
            m_picks.clear(); // 开始新的一次测量
        }
        m_picks.push_back({hit->entity, hit->point});
    }
    refreshMeasurement();
}

std::vector<FaceHighlight> MeasureTool::faceHighlights(const std::shared_ptr<const LoadedModel>& model) const
{
    return model == m_model ? m_faceHighlights : std::vector<FaceHighlight>();
}

void MeasureTool::reset()
{
    adoptModel(m_document ? m_document->model() : nullptr);
    setActive(false);
}

void MeasureTool::adoptModel(const std::shared_ptr<const LoadedModel>& model)
{
    if (m_model != model) {
        clear();
        m_model = model;
    }
}

void MeasureTool::clear()
{
    m_hover.reset();
    if (m_picks.empty()) {
        refreshHighlights();
        refreshMarks();
    } else {
        m_picks.clear();
        refreshMeasurement();
    }
}

void MeasureTool::clearIfPickHidden()
{
    const std::shared_ptr<const InstanceDisplay> display = m_assembly->display();
    if (m_picks.empty() || !display || display->model != m_model) {
        return;
    }
    for (const MeasureTarget& pick : m_picks) {
        std::size_t index = pick.entity.instance;
        for (std::size_t part = 0; part < pick.entity.part; ++part) {
            index += m_model->parts[part].instances.size();
        }
        if (display->flags[index] & InstanceHidden) {
            m_picks.clear();
            refreshMeasurement();
            return;
        }
    }
}

bool MeasureTool::isPicked(const EntityRef& entity) const
{
    return std::any_of(m_picks.begin(), m_picks.end(),
                       [&](const MeasureTarget& pick) { return pick.entity == entity; });
}

void MeasureTool::refreshMeasurement()
{
    m_measurement = m_picks.empty() ? Measurement() : Measure(*m_model, m_picks, m_distanceMode);

    const std::shared_ptr<const InstanceDisplay> display = m_assembly ? m_assembly->display() : nullptr;
    const bool hasNames = display && display->model == m_model;
    QList<MeasurePickRow> pickRows;
    for (std::size_t i = 0; i < m_picks.size(); ++i) {
        const EntityRef& entity = m_picks[i].entity;
        MeasurePickRow row;
        row.key = qint64(i) + 1;
        if (i < m_measurement.targets.size()) {
            row.kindName = KindName(m_measurement.targets[i].kind);
        }
        if (hasNames) {
            row.partName = m_assembly->instanceLabel(entity.part, entity.instance);
        }
        pickRows.append(row);
    }

    QList<MeasureResultRow> resultRows;
    bool hasSeparator = false;
    for (const MeasuredValue& value : m_measurement.values) {
        const bool isOwnOfPair = m_picks.size() == 2 && value.target > 0;
        if (isOwnOfPair && !hasSeparator) {
            hasSeparator = true;
            MeasureResultRow separator;
            separator.key = -1;
            separator.separator = true;
            resultRows.append(separator);
        }
        MeasureResultRow row;
        row.key = qint64(value.quantity) * 3 + value.target;
        row.label = QuantityName(value.quantity);
        if (isOwnOfPair) {
            row.label.prepend(value.target == 1 ? QStringLiteral("① ") : QStringLiteral("② "));
        }
        row.valueText = FormatValue(value);
        row.unit = IsAngle(value.quantity) ? QStringLiteral("°") : QStringLiteral("mm");
        row.primary = resultRows.isEmpty() && HasPrimaryValue(m_measurement);
        row.direction = DirectionOf(value.quantity);
        resultRows.append(row);
    }
    m_pickRows.setRecords(pickRows);
    m_resultRows.setRecords(resultRows);
    refreshHighlights();
    refreshMarks();
    emit measurementChanged();
}

void MeasureTool::refreshHighlights()
{
    std::vector<FaceHighlight> highlights;
    const auto append = [&](const EntityRef& entity, float strength) {
        if (entity.kind == EntityKind::Face) {
            highlights.push_back({entity.part, entity.instance, entity.index, strength});
        }
    };
    if (m_hover && !isPicked(m_hover->entity)) { // 已选中的不再变浅
        append(m_hover->entity, kHoverStrength);
    }
    for (const MeasureTarget& pick : m_picks) {
        append(pick.entity, 1.0f);
    }
    if (m_faceHighlights != highlights) {
        m_faceHighlights = std::move(highlights);
        emit faceHighlightsChanged();
    }
}

void MeasureTool::refreshMarks()
{
    const QPointF center = m_camera.viewportCenter();
    const QRectF view(0.0, 0.0, 2.0 * center.x(), 2.0 * center.y());
    const QRectF strokeArea = view.adjusted(-kClipMargin, -kClipMargin, kClipMargin, kClipMargin);
    QList<MeasureStroke> strokes;
    QList<MeasureDot> dots;
    QList<MeasureLabel> labels;

    // 每个标记有自己固定的位置，key 由它得出：相机变化时只更新坐标，不重建条目
    enum StrokeSlot {
        HoverSlot,
        FirstEdgeSlot,
        FirstAxisSlot = FirstEdgeSlot + 2,
        FirstExtensionSlot = FirstAxisSlot + 2,
        FirstDeltaSlot = FirstExtensionSlot + 2,
        DimensionSlot = FirstDeltaSlot + 3,
    };
    const auto appendLine = [&](int slot, StrokeKind kind, const std::array<double, 3>& from,
                                const std::array<double, 3>& to) {
        AppendStroke(strokes, slot, kind, {project(from), project(to)}, strokeArea);
    };
    const auto appendEdge = [&](int slot, StrokeKind kind, const EntityRef& entity) {
        const ModelPart& part = m_model->parts[entity.part];
        const EdgeGeometry& edge = part.geometry.edges[entity.index];
        QList<QPointF> points;
        points.reserve(edge.pointCount);
        for (std::uint32_t i = 0; i < edge.pointCount; ++i) {
            const std::size_t vertex = part.geometry.edgePoints[std::size_t{edge.firstPoint} + i];
            points.append(project(
                TransformToWorld(part.instances[entity.instance], &part.mesh.positions[vertex * 3])));
        }
        AppendStroke(strokes, slot, kind, points, strokeArea);
    };
    const auto appendDot = [&](int key, const std::array<double, 3>& point, bool hovered) {
        const QPointF position = project(point);
        if (view.contains(position)) {
            dots.append({key, position, hovered});
        }
    };
    const auto appendLabel = [&](LabelKind kind, int key, const QPointF& position, const QString& text) {
        if (view.contains(position)) {
            labels.append({key, kind, position, text});
        }
    };

    if (m_hover && !isPicked(m_hover->entity)) {
        if (m_hover->entity.kind == EntityKind::Edge) {
            appendEdge(HoverSlot, HoveredEdge, m_hover->entity);
        } else if (m_hover->entity.kind == EntityKind::Vertex) {
            appendDot(0, m_hover->point, true);
        }
    }
    for (std::size_t i = 0; i < m_picks.size(); ++i) {
        if (m_picks[i].entity.kind == EntityKind::Edge) {
            appendEdge(FirstEdgeSlot + int(i), SelectedEdge, m_picks[i].entity);
        }
    }

    const std::vector<TargetInfo>& targets = m_measurement.targets;
    if (targets.size() == 2) {
        for (int i = 0; i < 2; ++i) {
            if (targets[i].axis) {
                appendLine(FirstAxisSlot + i, AxisLine, targets[i].axis->from, targets[i].axis->to);
            }
        }
    }
    if (m_measurement.span) {
        // 有距离时前四项依次是距离、ΔX、ΔY、ΔZ
        const std::vector<MeasuredValue>& values = m_measurement.values;
        const std::array<double, 3>& from = (*m_measurement.span)[0];
        const std::array<double, 3>& to = (*m_measurement.span)[1];
        // 最小、最大距离时，端点在圆周上的一侧不画延伸线：从圆心、轴线画过去只是一条多余的半径。
        // 圆柱面只有两个都是圆柱面时端点才在圆周上，与圆边配对时它是一条轴线
        const bool isExtreme = values.front().quantity == Quantity::MinimumDistance
                               || values.front().quantity == Quantity::MaximumDistance;
        const bool areCylinders = targets[0].kind == TargetKind::CylinderFace
                                  && targets[1].kind == TargetKind::CylinderFace;
        for (int i = 0; i < 2; ++i) {
            const bool isOnRound = targets[i].kind == TargetKind::CircleEdge
                                   || targets[i].kind == TargetKind::ArcEdge || areCylinders;
            if (!isExtreme || !isOnRound) {
                appendLine(FirstExtensionSlot + i, ExtensionLine, targets[i].anchor, (*m_measurement.span)[i]);
            }
        }

        std::array<bool, 3> isShown;
        for (int axis = 0; axis < 3; ++axis) {
            isShown[axis] = FormatNumber(values[1 + axis]).toDouble() != 0.0;
        }
        if (std::count(isShown.begin(), isShown.end(), true) >= 2) {
            std::array<double, 3> corner = from;
            for (int axis = 0; axis < 3; ++axis) {
                std::array<double, 3> next = corner;
                next[axis] = to[axis];
                if (isShown[axis]) {
                    appendLine(FirstDeltaSlot + axis, StrokeKind(DeltaXLine + axis), corner, next);
                    appendLabel(LabelKind(DeltaXLabel + axis), DeltaXLabel + axis,
                                LabelPosition(project(corner), project(next)), FormatValue(values[1 + axis]));
                }
                corner = next;
            }
        }
        appendLine(DimensionSlot, DimensionLine, from, to);
        appendDot(3, from, false);
        appendDot(4, to, false);
        appendLabel(DistanceLabel, DistanceLabel, LabelPosition(project(from), project(to)),
                    FormatValue(values.front()));
    }

    for (std::size_t i = 0; i < m_picks.size(); ++i) {
        if (m_picks[i].entity.kind == EntityKind::Vertex) {
            appendDot(1 + int(i), m_picks[i].point, false);
        }
        // 两个序号的 key 接在各种标签之后
        appendLabel(NumberBadge, DeltaZLabel + 1 + int(i), project(m_picks[i].point) + kBadgeOffset,
                    QString::number(i + 1));
    }
    if (m_picks.size() == 1 && HasPrimaryValue(m_measurement)) {
        const MeasuredValue& primary = m_measurement.values.front();
        QString text = FormatValue(primary);
        if (primary.quantity == Quantity::Diameter || primary.quantity == Quantity::RingDiameter) {
            text.prepend(QStringLiteral("Ø "));
        } else if (primary.quantity == Quantity::Radius) {
            text.prepend(QStringLiteral("R "));
        }
        appendLabel(OwnValueLabel, OwnValueLabel, project(m_picks[0].point) + kBadgeOffset + kOwnValueOffset,
                    text);
    }
    m_strokes.setRecords(strokes);
    m_dots.setRecords(dots);
    m_labels.setRecords(labels);
}

QPointF MeasureTool::project(const std::array<double, 3>& worldPoint) const
{
    // 先用 double 减去原点再转 float，与绘制相同
    return m_camera.project(QVector3D(float(worldPoint[0] - m_sceneOrigin[0]),
                                      float(worldPoint[1] - m_sceneOrigin[1]),
                                      float(worldPoint[2] - m_sceneOrigin[2])));
}

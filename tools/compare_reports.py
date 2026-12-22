"""比对 stepbench 的两份报告：检查结果是否一致，并打印耗时、内存和缓存对比。

一致且未超出内存上限时返回 0，否则返回 1。
"""
import argparse
import json
import math
import sys

RELATIVE_TOLERANCE = 1e-6
FACE_TYPES = ("plane", "cylinder", "cone", "sphere", "torus", "other")
MB = 1024 ** 2
GB = 1024 ** 3


def load(path):
    with open(path, encoding="utf-8") as file:
        return json.load(file)


def diagonal(box):
    return math.dist(box[:3], box[3:])


def relative_error(a, b):
    return abs(a - b) / max(abs(a), abs(b)) if a != b else 0.0


def integer_fields(part):
    return (part["instances"], part["solids"], part["faces"],
            *(part["faces_by_type"][name] for name in FACE_TYPES))


def sort_key(part):
    return (*integer_fields(part), part["volume"], part["area"], *part["bbox"],
            *min(part["instance_centers"]))


def compare_box(name, box_a, box_b, problems):
    limit = RELATIVE_TOLERANCE * diagonal(box_a)
    worst = max(abs(a - b) for a, b in zip(box_a, box_b))
    if not worst <= limit:
        problems.append(f"{name} 最大相差 {worst:.6g}，允许 {limit:.6g}：{box_a} / {box_b}")


def compare_relative(name, a, b, problems):
    error = relative_error(a, b)
    if not error <= RELATIVE_TOLERANCE:
        problems.append(f"{name} 相对误差 {error:.3g}：{a!r} / {b!r}")


def compare_centers(name, centers_a, centers_b, limit, problems):
    """逐个比较实例中心。先按字典序配对；坐标相等的实例可能因舍入误差排序不同，再按就近配对复查。"""
    def close(a, b):
        return all(abs(x - y) <= limit for x, y in zip(a, b))

    remaining = sorted(centers_b)
    if len(centers_a) == len(centers_b) and all(map(close, sorted(centers_a), remaining)):
        return
    for center in sorted(centers_a):
        match = next((i for i, other in enumerate(remaining) if close(center, other)), None)
        if match is not None:
            remaining.pop(match)
            continue
        nearest = min((math.dist(center, other) for other in centers_b), default=math.inf)
        problems.append(f"{name} 的实例中心 {center} 在待验报告里没有对应位置，"
                        f"最近的相距 {nearest:.6g}，允许 {limit:.6g}")


def compare_part(a, b, center_limit, problems, warnings):
    label = f"零件“{a['name']}”/“{b['name']}”"
    if integer_fields(a) != integer_fields(b):
        problems.append(f"{label} 的 (instances, solids, faces, {', '.join(FACE_TYPES)}) 不同："
                        f"{integer_fields(a)} / {integer_fields(b)}")
        return
    compare_relative(f"{label} volume", a["volume"], b["volume"], problems)
    compare_relative(f"{label} area", a["area"], b["area"], problems)
    compare_box(f"{label} bbox", a["bbox"], b["bbox"], problems)
    compare_centers(label, a["instance_centers"], b["instance_centers"], center_limit, problems)
    if a["faces_without_mesh"] != b["faces_without_mesh"]:
        problems.append(f"{label} 没有网格的面数不同："
                        f"{a['faces_without_mesh']} / {b['faces_without_mesh']}")
    if a["triangles"] != b["triangles"]:
        warnings.append(f"{label} 三角形数不同：{a['triangles']} / {b['triangles']}")


def compare_parts(base, other, problems, warnings):
    center_limit = RELATIVE_TOLERANCE * diagonal(base["assembly_bbox"])
    remaining = sorted(other["parts"], key=sort_key)
    unmatched = []
    # 几何相同、位置不同的零件靠实例中心区分，所以先找完全符合的，剩下的再按顺序配对并报告差异
    for a in sorted(base["parts"], key=sort_key):
        for i, b in enumerate(remaining):
            if (integer_fields(a) != integer_fields(b)
                    or relative_error(a["volume"], b["volume"]) > RELATIVE_TOLERANCE):
                continue
            differences, notes = [], []
            compare_part(a, b, center_limit, differences, notes)
            if not differences:
                warnings.extend(notes)
                remaining.pop(i)
                break
        else:
            unmatched.append(a)
    for a, b in zip(unmatched, remaining):
        compare_part(a, b, center_limit, problems, warnings)


def check_consistency(base, other):
    problems, warnings = [], []
    for name in ("unique_parts", "instances_total", "empty_parts"):
        if base[name] != other[name]:
            problems.append(f"{name} 不同：{base[name]} / {other[name]}")
    if base["unique_parts"] == 0:
        problems.append("基线报告里没有零件，无法证明一致")
    for title, report in (("基线", base), ("待验", other)):
        for failed in report["failed_parts"]:
            problems.append(f"{title}报告有失败零件“{failed['name']}”：{failed['reason']}")
    if len(base["parts"]) == len(other["parts"]):
        compare_parts(base, other, problems, warnings)
    compare_box("assembly_bbox", base["assembly_bbox"], other["assembly_bbox"], problems)
    compare_relative("total_volume", base["total_volume"], other["total_volume"], problems)
    compare_relative("total_area", base["total_area"], other["total_area"], problems)
    return problems, warnings


def size(value):
    return f"{value / GB:.3f} GB ({value / MB:,.1f} MB)"


def print_report(title, report):
    print(f"\n[{title}] {report['mode']}  {report['file']}  ({report['file_bytes'] / MB:.1f} MB)")
    for stage in report["stages"]:
        print(f"  {stage['name']:<10} {stage['seconds']:>9.2f} 秒   结束时私有内存 "
              f"{size(stage['private_bytes'])}")
    print(f"  {'total':<10} {report['total_seconds']:>9.2f} 秒")
    print(f"  峰值工作集   {size(report['peak_working_set_bytes'])}")
    print(f"  峰值私有内存 {size(report['peak_private_bytes'])}")
    print(f"  没有网格的面 {sum(part['faces_without_mesh'] for part in report['parts'])} 个")
    samples = report["convert_private_bytes"]
    print("  convert 采样 " + "，".join(
        f"{name} {samples[name] / MB:,.1f} MB" for name in ("first_part", "last_part", "max")))
    print("  缓存         " + "，".join(
        f"{name} {value / MB:,.2f} MB" for name, value in report["cache_bytes"].items()))


def print_limited(title, lines, limit=20):
    if lines:
        print(f"\n{title}（{len(lines)} 项）：")
        for line in lines[:limit]:
            print("  " + line)
        if len(lines) > limit:
            print(f"  …其余 {len(lines) - limit} 项省略")


def main():
    # 输出可能重定向到文件或被 CTest 捕获，统一用 UTF-8
    sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description="比对 stepbench 的两份报告")
    parser.add_argument("baseline", help="基线报告.json")
    parser.add_argument("candidate", help="待验报告.json")
    parser.add_argument("--peak-limit-gb", type=float, help="待验报告的私有内存峰值上限（GB）")
    args = parser.parse_args()
    base, other = load(args.baseline), load(args.candidate)

    print_report("基线", base)
    print_report("待验", other)
    ratio = other["peak_private_bytes"] / base["peak_private_bytes"]
    print(f"\n待验峰值私有内存是基线的 {ratio:.1%}")

    problems, warnings = check_consistency(base, other)
    print_limited("警告", warnings)
    print_limited("不一致", problems)
    print(f"\n一致性检查：{'不一致' if problems else '一致'}")

    failed = bool(problems)
    if args.peak_limit_gb is not None:
        exceeded = other["peak_private_bytes"] > args.peak_limit_gb * GB
        print(f"内存上限检查：峰值 {size(other['peak_private_bytes'])}，"
              f"上限 {args.peak_limit_gb:g} GB，{'超出' if exceeded else '通过'}")
        failed = failed or exceeded
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

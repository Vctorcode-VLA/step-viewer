# 启动 aqtinstall，并在运行时纠正它拼的仓库目录名（不修改 aqtinstall 自己的文件）。
# 原因：Qt 6.11 起 Windows 桌面套件按编译器分目录存放（例如 qt6_6121/qt6_6121_mingw/），
# aqtinstall 3.3.0 仍去 qt6_6121/qt6_6121/ 找，查不到。
# 用法与 aqt 相同，安装命令见 README.md 的“构建与运行”。
import sys

import aqt
import aqt.metadata as metadata

_original = metadata.QtRepoProperty.extension_for_arch


def _extension_for_arch(architecture, is_version_ge_6):
    if architecture == "win64_mingw":
        return "mingw"
    return _original(architecture, is_version_ge_6)


metadata.QtRepoProperty.extension_for_arch = staticmethod(_extension_for_arch)

if __name__ == "__main__":
    sys.exit(aqt.main())

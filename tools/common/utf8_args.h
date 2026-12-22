// 以 UTF-8 取得命令行参数。
// Windows 上 main 的 argv 使用本地代码页（如 GBK），而 OpenCASCADE 的文件接口要求 UTF-8 路径。
#pragma once

#include <string>
#include <vector>

// 返回值第 0 项是程序名，与 argv 一致。
std::vector<std::string> Utf8CommandLineArgs();

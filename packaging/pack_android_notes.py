"""把安卓版的使用说明、第三方许可说明和许可原文打成一个压缩包，与 APK 一起发布。

    python packaging/pack_android_notes.py <电脑版的发布文件夹> <输出.zip> [Apache 许可原文]

APK 是单个文件，带不了这些说明。Qt 和 OpenCASCADE 的许可原文与电脑版相同，直接取自
cmake --install 生成的发布文件夹；Apache 许可的原文默认取自 MinGW 自带的那一份。
"""
import pathlib
import sys
import zipfile

APACHE_LICENSE = r'D:\Qt\Tools\mingw1510_64\licenses\openssl\LICENSE.txt'


def main():
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    desktop_package = pathlib.Path(sys.argv[1])
    output = pathlib.Path(sys.argv[2])
    apache_license = pathlib.Path(sys.argv[3] if len(sys.argv) == 4 else APACHE_LICENSE)
    packaging = pathlib.Path(__file__).resolve().parent

    files = [(packaging / name, name) for name in ('安卓版使用说明.txt', '安卓版第三方许可.txt')]
    for library in ('Qt', 'OpenCASCADE'):
        folder = desktop_package / 'licenses' / library
        texts = sorted(folder.glob('*'))
        if not texts:
            sys.exit(f'没有找到许可原文：{folder}')
        files += [(text, f'licenses/{library}/{text.name}') for text in texts]
    files.append((apache_license, 'licenses/Apache-2.0.txt'))

    with zipfile.ZipFile(output, 'w', zipfile.ZIP_DEFLATED) as archive:
        for source, name in files:
            archive.write(source, name)
    print(f'已生成：{output}（{len(files)} 个文件）')


if __name__ == '__main__':
    main()

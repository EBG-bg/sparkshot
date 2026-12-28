# 开源许可与鸣谢

SparkShot 1.0.2 基于 [Flameshot 的 36a6cd27 提交](https://github.com/flameshot-org/flameshot/commit/36a6cd27128ac23fdc58b96e7172e460b9682b82) 独立维护，项目代码遵循 [GNU GPL v3 或更高版本](LICENSE)。本项目于 2026 年修改了 Windows 截图、托盘、快捷键、窗口预选、标注编辑器和打包配置，并加入了支持自动和手动滚动的长截图。原有版权声明、源文件署名和提交历史均予保留。

感谢 Alejandro Sirgo Rica（lupoDharkael）、[Flameshot 贡献者](https://github.com/flameshot-org/flameshot/graphs/contributors)及各语言翻译者。框选相关代码也沿用了 Christian Kaiser 的 [Lightscreen](https://github.com/ckaiser/Lightscreen) 和 Luca Gugelmann 的 KSnapshot 中的工作。各部分的版权与适用条件见相应源文件。

## 图标与界面组件

- Flameshot 标志及其衍生图标使用 [Free Art License 1.3](https://github.com/EBG-bg/sparkshot/blob/v1.0.2/data/img/app/flameshotLogoLicense.txt)。原作可在 [Flameshot 图标目录](https://github.com/flameshot-org/flameshot/tree/36a6cd27128ac23fdc58b96e7172e460b9682b82/data/img/app) 找到。
- 原有工具图标来自 [Google Material Design Icons](https://github.com/google/material-design-icons)，采用 [Apache License 2.0](https://github.com/EBG-bg/sparkshot/blob/v1.0.2/data/img/material/LICENSE.txt)。长截图图标由 SparkShot 项目绘制。
- [Qt-Color-Widgets](https://gitlab.com/mattbas/Qt-Color-Widgets/-/tree/5d52e907e50dc88cf969b41cea44665ff6c475b1) 来自 Mattia Basaglia、Calle Laakkonen、caryoscelus、Jeremy Borgman 等贡献者。见 [LGPL v3](licenses/LGPL-3.0.txt) 和 [链接例外](licenses/Qt-Color-Widgets-exception.txt)。
- [QHotkey](https://github.com/flameshot-org/QHotkey/tree/d7063877c14d5ae2b489dc70bbe02e76a43bf38b) 来自 Felix Barz 及贡献者。见 [BSD 3-Clause](licenses/QHotkey-BSD-3-Clause.txt)。
- [KDSingleApplication 1.2.1](https://github.com/KDAB/KDSingleApplication/tree/b63420aebb78df20e37310bb090f075990a5a4f6) 来自 Klarälvdalens Datakonsult AB（KDAB）。见 [版权声明](licenses/KDSingleApplication.txt)、[MIT 许可](licenses/KDSingleApplication-MIT.txt) 和 [BSD 3-Clause](licenses/KDSingleApplication-BSD-3-Clause.txt)。

## Windows 运行库和源码

Windows x64 发行包动态链接 Qt 6.9.3，版权归 The Qt Company Ltd. 及其他贡献者所有。随包提供 [LGPL v3](licenses/LGPL-3.0.txt)、[GPL v3](LICENSE) 与 [Qt 第三方声明](licenses/Qt-6.9.3-notices.txt)。可用兼容的修改版 Qt 动态库替换相应文件。

- [SparkShot 1.0.2 对应源码](https://github.com/EBG-bg/sparkshot/releases/download/v1.0.2/sparkshot-1.0.2-source.zip) 含上面三个 C++ 依赖的固定版本和构建脚本。
- [Qt Base](https://download.qt.io/archive/qt/6.9/6.9.3/submodules/qtbase-everywhere-src-6.9.3.tar.xz)、[Qt SVG](https://download.qt.io/archive/qt/6.9/6.9.3/submodules/qtsvg-everywhere-src-6.9.3.tar.xz)、[Qt Image Formats](https://download.qt.io/archive/qt/6.9/6.9.3/submodules/qtimageformats-everywhere-src-6.9.3.tar.xz)、[Qt Translations](https://download.qt.io/archive/qt/6.9/6.9.3/submodules/qttranslations-everywhere-src-6.9.3.tar.xz) 均可从 Qt 官方档案下载。
- Microsoft Visual C++ 运行库由 Microsoft 提供，适用其各自的许可。

Flameshot 的早期支持者及赞助方列在 [README 的鸣谢部分](README.md#许可和鸣谢)。感谢这些项目和社区长期的工作。

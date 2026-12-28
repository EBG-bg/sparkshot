# SparkShot 📸

**按 Ctrl+Alt+A 截图，单击选窗口，拖动自由框选。在选区下方就能画图、写字和打码。**

SparkShot 是一款简洁高效的 Windows 截图工具，基于 [Flameshot](https://github.com/flameshot-org/flameshot) 独立维护。项目更新很少，优先做好日常截图和标注。

**Windows x64 · v1.0.0**　[下载安装包](https://github.com/EBG-bg/sparkshot/releases/download/v1.0.0/SparkShot-1.0.0-win64.msi) · [下载便携版](https://github.com/EBG-bg/sparkshot/releases/download/v1.0.0/sparkshot-1.0.0-win64.zip) · [发布说明和校验值](https://github.com/EBG-bg/sparkshot/releases/tag/v1.0.0)

安装后从开始菜单打开 SparkShot。便携版请先完整解压，再运行 `bin` 里的 `sparkshot.exe`。首次启动默认开启开机自启。已有测试版的用户请先从托盘退出旧版，保留自己的 `sparkshot.ini` 和 `data` 文件夹。

![用矩形和箭头标注示例图表，工具条下方展开了画笔色板和粗细调节](docs/sparkshot.png)

## 直接使用

1. 按 **Ctrl+Alt+A** 或单击托盘图标，从鼠标所在的屏幕开始截图。淡蓝色边框提示将要选中的窗口。选区内保持原亮度，外面默认压暗约 25%。
2. 在工具条上悬停可看名称和快捷键。单击画笔、箭头或文字就能开始标注。单击色块或右键点工具可展开色板，支持取色、输入色值和调整文字样式。
3. 选中马赛克后拖出遮盖范围。用滚轮、滑块或数字键调节强度，数值越大，方块越大。
4. 双击选区或点 **复制**。需要保留在桌面上时，点图钉。要退出常驻程序，右键单击托盘图标，选择 **退出**。

### 🕒 截取右键菜单或悬停提示

右键单击托盘图标，选择 **延时截图**，再选 1、3、5、10、30 或 60 秒。展开想截的菜单，把鼠标留在目标屏幕上。到时间后照常框选、标注和复制。

倒计时期间可以在托盘菜单里选择 **取消延时截图**。重新选择秒数会从头计时。按 **Ctrl+Alt+A** 或单击托盘图标会立即截图，同时取消倒计时。

![SparkShot 托盘右键菜单展开六档延时，当前指向 5 秒](docs/sparkshot-delay.png)

### 遮盖敏感信息

按 **B**，拖动框住订单号等内容。默认马赛克从遮盖框外侧取色，框内原图不参与生成。分享前请确认文字已完整框入，尤其留意边缘。

![在示例行程确认单上遮盖订单编号，马赛克强度调到 10](docs/sparkshot-mosaic.png)

## 常用快捷键

| 想做什么 | 默认按键 |
| --- | --- |
| 画笔、箭头、矩形框、实心矩形 | `P`、`A`、`S`、`R` |
| 文字、马赛克 | `T`、`B` |
| 展开或收起工具选项、从截图取色 | `空格`、`G` |
| 全选、移动选区、调整大小 | `Ctrl+A`、方向键、`Shift+方向键` |
| 完成文字输入、删除选中的标注 | `Ctrl+Enter`、`Delete` |
| 撤销、重做 | `Ctrl+Z`、`Ctrl+Shift+Z` |
| 复制、保存 | `Ctrl+C`、`Ctrl+S` |
| 重新框选、逐步退出当前操作 | `Ctrl+Backspace`、`Esc` |

再点一次当前工具即可退出绘制。此时可以拖动已有标注，双击文字修改内容，或右键点标注来调整颜色、粗细和前后顺序。

## 调整设置

用记事本打开 `sparkshot.ini`，改等号右侧的值并保存。截图快捷键会在保存后自动更新，不必重启。

| Windows 版本 | 配置文件 |
| --- | --- |
| 便携版 | `sparkshot.exe` 所在文件夹里的 `sparkshot.ini` |
| 安装版 | `文档\SparkShot\sparkshot.ini` |

改 `Shortcuts` 里的 `TAKE_SCREENSHOT=Ctrl+Alt+A` 可以换全局截图键。分号开头的中文是注释，应用不会把这些说明覆盖掉。其他常用项包括窗口预选、默认屏幕、开机启动和马赛克强度。如果提示快捷键被占用，先取消另一个程序的同键绑定，再保存文件。

首次运行会在配置目录创建中文模板。想关闭开机启动，可将 `startupLaunch` 改为 `false`，保存后退出并重新打开 SparkShot。画笔颜色、粗细等使用记录会在结束截图时保存到同一目录的 `data` 文件夹。

## 从源码构建

推荐使用 [包含依赖的源码包](https://github.com/EBG-bg/sparkshot/releases/download/v1.0.0/sparkshot-1.0.0-source.zip)。从 Git 仓库直接构建时，CMake 会联网获取三个固定版本的依赖。准备 Qt 6.9.3（MSVC 64 位，含 SVG、图像格式插件和翻译工具）、CMake 3.22 或更高版本及 Visual Studio C++ 构建工具。将 `QTDIR` 指向所用 Qt 的安装目录。

```powershell
cmake -S . -B build -A x64 "-DCMAKE_PREFIX_PATH=$env:QTDIR" -DCMAKE_BUILD_TYPE=Release -DUSE_PORTABLE_CONFIG=ON
cmake --build build --config Release
cpack --config build/CPackConfig.cmake -C Release -G ZIP -B dist
```

在 `dist` 目录取出便携包。构建 MSI 安装包时，另准备 WiX Toolset 3.14，使用新的构建目录，把 `USE_PORTABLE_CONFIG` 设为 `OFF`，再用 `-G WIX` 打包。

## 许可和鸣谢

SparkShot 代码遵循 [GPL-3.0-or-later](LICENSE)。程序保留 Flameshot 的逐文件版权说明、许可文件和 Git 历史。基于上游的代码贡献仍可在原有许可条件内使用。

- 感谢 [Alejandro Sirgo Rica](https://github.com/lupoDharkael) 和 Flameshot 的所有作者、贡献者。
- 早期支持者：[lupoDharkael](https://github.com/lupoDharkael)、[Cosmo](https://github.com/philpem)、[XerTheSquirrel](https://github.com/XerTheSquirrel)、[Sugus GNU/Linux 社区](https://github.com/SUGUS-GNULinux) 和 ismatori。
- 支持 Flameshot 发展的赞助方：[Namecheap](https://www.namecheap.com/)、[JetBrains](https://www.jetbrains.com/)、[SignPath](https://signpath.io/) 和 [addy.io](https://addy.io/)。
- 部分框选交互参考 Christian Kaiser 的 [Lightscreen](https://github.com/ckaiser/Lightscreen) 和 Luca Gugelmann 的 KSnapshot。感谢 Mattia Basaglia、Felix Barz、KDAB、Qt 社区和图标作者。完整出处见 [第三方许可和鸣谢](THIRD_PARTY.md)。

新功能和修复欢迎提交 Issue 或 PR。SparkShot 刻意保持更新频率较低，并优先合并能让日常截图更直接的改进。

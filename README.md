# SparkShot 📸

**简洁高效，开箱即食。** 启动后按 **Ctrl+Alt+A**，单击选窗口，也能跨屏拖出一张图。在选区下方就能画图、写字和打码。

SparkShot 是一款基于 [Flameshot](https://github.com/flameshot-org/flameshot) 独立维护的 Windows 截图工具。

**Windows x64 · v1.0.2**　[下载安装包](https://github.com/EBG-bg/sparkshot/releases/download/v1.0.2/SparkShot-1.0.2-win64.msi) · [下载便携版](https://github.com/EBG-bg/sparkshot/releases/download/v1.0.2/sparkshot-1.0.2-win64.zip) · [发布说明和校验值](https://github.com/EBG-bg/sparkshot/releases/tag/v1.0.2)

安装后从开始菜单打开 SparkShot。便携版请先完整解压，再运行 `bin` 里的 `sparkshot.exe`。首次启动默认开启开机自启。要换快捷键、改语言或关闭自启，请看[配置文件在哪](#配置文件在哪)。

> **关于更新**　日常截图和标注无需定期升级，SparkShot 也不会主动检查更新。后续更新预计很少，也可能不再发布新版本。

如果要升级，请先从托盘退出旧版，保留自己的 `sparkshot.ini` 和 `data` 文件夹。便携版建议解压到新目录，再把这两项复制到新版 `sparkshot.exe` 旁。

![用矩形和箭头标注示例图表，工具条下方展开了画笔色板和粗细调节](docs/sparkshot.png)

## 直接使用

1. 按 **Ctrl+Alt+A** 或单击托盘图标，从鼠标所在的屏幕开始截图。淡蓝色边框提示将要选中的窗口。选区内保持原亮度，外面默认压暗约 25%。
2. 在工具条上悬停可看名称和快捷键。单击画笔、箭头或文字就能开始标注。单击色块或右键点工具可展开色板，支持取色、输入色值和调整文字样式。
3. 选中马赛克后拖出遮盖范围。用滚轮、滑块或数字键调节强度，数值越大，方块越大。
4. 双击选区或点 **复制**。需要保留在桌面上时，点图钉。要退出常驻程序，右键单击托盘图标，选择 **退出**。

### 截长图

**按 Ctrl+Alt+A，框住聊天记录或网页正文，点图钉左侧的「长截图」。** 程序会自动向下滚动，滚到末尾就直接进入长图编辑。只框一个滚动区域，把选区中心放在正文里，尽量避开侧栏、固定菜单、滚动条和输入框。

- **从最新消息往上截**　聊天已停在底部，自动向下滚不动时，点 **自动向上** 即可补截历史消息。也可以把指针移进选区，直接向上滚动。截好的消息仍按从旧到新的顺序排列。
- **随时接手**　自动滚动时，在选区内用滚轮接手，或点浮窗的 **手动滚动**。浮窗会按刚才的滚动方向显示 **自动向上** 或 **自动向下**，点一下就能继续自动滚动。
- **滚得太快没接上**　看到「往回滚一点」时，反向滚几行，直到画面和已截部分有重叠。提示「已接上」后再继续。已拼好的部分会保留。
- **结束截图**　点 **完成**，在长图窗口用滚轮查看整张图。照常画图、写字和打码，按住 **Ctrl** 滚动可调工具粗细。点 **复制** 或 **保存** 得到整张原分辨率长图。截图过程中点 **取消** 或按 **Esc** 可回到原选区。

长截图仅支持单个屏幕。选区跨屏时，按钮会变灰，把整个选区移回一块屏幕即可恢复。请先截长图再做标注。已有标注时，先撤销这些标注才能开始。

### 把两块屏幕上的内容截成一张图

**在一块屏幕上按住鼠标左键，拖到另一块屏幕再松开。** 可以直接标注、复制或保存整张图。快捷键、单击托盘图标和延时截图都支持跨屏。显示器错开时，选区内没有屏幕覆盖的部分会保持透明。保存为 **PNG** 能保留透明区域，JPEG 不支持透明。

- **重新选范围**　按 **Ctrl+Backspace**，在任一屏重新框选。按 **Ctrl+A** 默认选中当前屏幕。
- **取消截图**　鼠标在哪块屏幕都能按 **Esc**。正在标注时，先按 Esc 收起选项或退出工具。没在编辑时，也可右键单击空白处取消截图，右键点工具或标注仍能调整选项。
- **只截一块屏幕**　将 `allowCrossScreenSelection` 改为 `false`，框选前仍能移动鼠标换屏，拖动后限定在这一屏。想每次先手动选屏，可将 `captureActiveMonitor` 改为 `false`，单击缩略图或按图上的数字键选屏。

### 🕒 截取右键菜单或悬停提示

右键单击托盘图标，选择 **延时截图**，默认可选 1、3、5、10、30 或 60 秒，也可以[自定义延时秒数](#自定义延时秒数)。展开想截的菜单，把鼠标留在目标屏幕上。到时间后照常框选、标注和复制。

倒计时期间可以在托盘菜单里选择 **取消延时截图**。重新选择秒数会从头计时。按 **Ctrl+Alt+A** 或单击托盘图标会立即截图，同时取消倒计时。

![SparkShot 托盘右键菜单展开六档延时，当前指向 5 秒](docs/sparkshot-delay.png)

### 遮盖敏感信息

按 **B**，拖动框住订单号等内容。默认马赛克从遮盖框外侧取色，框内原图不参与生成。分享前请确认文字已完整框入，尤其留意边缘。

![在示例行程确认单上遮盖订单编号，马赛克强度调到 10](docs/sparkshot-mosaic.png)

## 常用快捷键

| 想做什么 | 默认按键 |
| --- | --- |
| 画笔、直线、箭头 | `P`、`D`、`A` |
| 矩形框、实心矩形、椭圆 | `S`、`R`、`C` |
| 荧光笔、文字、马赛克、反色 | `M`、`T`、`B`、`I` |
| 展开或收起工具选项、从截图取色 | `空格`、`G` |
| 全选、切换到移动选区工具 | `Ctrl+A`、`Ctrl+M` |
| 移动选区、调整大小 | 方向键、`Shift+方向键` |
| 完成文字输入、删除选中的标注 | `Ctrl+Enter`、`Delete` |
| 撤销、重做 | `Ctrl+Z`、`Ctrl+Shift+Z` |
| 复制、保存 | `Ctrl+C`、`Ctrl+S` |
| 重新框选、逐步退出当前操作 | `Ctrl+Backspace`、`Esc` |

再点一次当前工具即可退出绘制。此时可以拖动已有标注，双击文字修改内容，或右键点标注来调整颜色、粗细和前后顺序。

## 配置文件在哪

| 版本 | 配置文件 | 怎么找 |
| --- | --- | --- |
| 便携版 ZIP | `bin\sparkshot.ini` | 解压后就有，和 `sparkshot.exe` 放在一起。旧版没有 `bin` 时，直接看程序所在文件夹。 |
| 安装版 MSI | `文档\SparkShot\sparkshot.ini` | 首次启动后按 **Win+R**，输入 `shell:Personal` 打开当前的“文档”，再进入 `SparkShot`。文档移到 OneDrive 或其他盘也适用。 |

启动时若缺少 `sparkshot.ini`，程序会用内置模板新建，已有文件会保留。如果默认位置无法新建文件，程序会改用 `%LOCALAPPDATA%` 下的应用配置目录。

**找不到文件时**，用资源管理器进入 `sparkshot.exe` 所在文件夹，在地址栏输入 `powershell` 并回车，再运行 `.\sparkshot.exe config`，即可打开这个版本使用的配置。

只需用记事本编辑 **`sparkshot.ini`**。程序旁的 [`sparkshot.ini.example`](sparkshot.ini.example) 是示例模板。结束截图时，画笔颜色、粗细等会自动保存到配置旁的 `data\state.ini`，你写的设置和注释都会保留。

**旧配置缺少新选项时**，保留原文件，只从新版示例里复制需要的几行。快捷键放在 `[Shortcuts]` 下，跨屏、放大镜等设置放在 `[General]` 下，延时秒数放在 `[CaptureDelays]` 下。已有的设置直接改值，分组名和设置名都只写一次。

### 自定义延时秒数

在 `sparkshot.ini` 末尾找到 `[CaptureDelays]`，**每行写一个正整数**，单位是秒。直接增删数字或调整行序即可，不用写 `s`、逗号或等号。旧配置没有这个分组时，可把下面这段加到文件末尾。

```ini
[CaptureDelays]
1
3
5
10
30
60
```

例如在 `5` 和 `10` 之间插入一行 `8`，按 **Ctrl+S** 保存。下次右键打开托盘菜单，**延时截图** 里就会多出 `8s`。正在进行的倒计时不受影响。

菜单按行序显示，重复秒数只保留第一次。空行、注释和无效值会跳过。删掉整个分组或没有有效秒数时，菜单恢复上面的六档默认值。

### 改快捷键和界面语言

保留英文分组名和等号左边的设置名，只改右边的值，按 **Ctrl+S** 保存。以 `;` 开头的简体中文是注释。开关用 `true` 开启、`false` 关闭。

- **全局截图键**　在 `[Shortcuts]` 下修改 `TAKE_SCREENSHOT=Ctrl+Alt+A`，保存后自动生效。鼠标悬停在托盘图标上可查看当前快捷键。新键被占用时，程序会保留原来可用的键。首次启动就有冲突时，可先单击托盘图标截图。
- **标注和选区快捷键**　在 `[Shortcuts]` 下改，下一次截图生效。例如 `TYPE_DRAWER=D` 画直线，`TYPE_SELECT_ALL=Ctrl+A` 全选，`TYPE_CANCEL=Ctrl+Backspace` 重新框选。序号默认没有快捷键，可加 `TYPE_CIRCLECOUNT=N`。避免给两个操作分配同一个键。
- **停用快捷键**　保留等号，清空右边的值。例如 `TAKE_SCREENSHOT=` 停用全局截图键，仍可单击托盘图标截图。`TYPE_PENCIL=无` 只停用画笔快捷键，工具条上的画笔仍能用。填 `none` 也行，大小写不限。**删除整行会恢复默认键**。Esc 保留给取消操作。
- **界面语言**　新配置默认使用简体中文。要切换语言，修改 `[General]` 下的 `uiLanguage=zh_CN`，旧配置缺少这行时可自行补上。`auto` 跟随系统，`en` 选英语，`zh_TW` 选繁体中文。更多代码见程序旁 `translations` 文件夹里的 `Internationalization_语言代码.qm`。未翻译的内容可能显示英文，配置注释始终保留简体中文。
- **开机启动**　将 `[General]` 下的 `startupLaunch` 改为 `false` 即可关闭。

改完界面语言或开机启动，右键单击托盘图标，选择 **退出**，再打开 SparkShot。

### 调整截图和标注

以下设置都放在 `[General]` 下，保存后下次截图生效。

| 默认设置 | 调整效果 |
| --- | --- |
| `allowCrossScreenSelection=true` | 允许跨屏拖选成一张图。关闭后每次只框选一屏。 |
| `captureActiveMonitor=true` | 从鼠标所在屏幕开始。关闭后先手动选一屏，只截选定的屏幕。 |
| `selectAllScreens=false` | 全选默认只选当前屏。开启后，跨屏模式下全选所有屏幕。 |
| `rightClickToCancel=true` | 没在编辑时，右键单击空白处取消截图。 |
| `snapToWindow=true` | 单击选中窗口。关闭后仍能拖动框选。 |
| `copyOnDoubleClick=true` | 双击选区复制到剪贴板。 |
| `showMagnifier=false` | 改为 `true`，框选时在鼠标旁显示放大镜。 |
| `squareMagnifier=false` | 放大镜默认是圆形。开启后改为方形。 |
| `showSelectionGeometry=4` | 选区尺寸和坐标提示的位置。0 关闭，1 左上，2 左下，3 右上，4 右下，5 居中。 |
| `showSelectionGeometryHideTime=3000` | 停止调整选区后，提示保留 3000 毫秒（3 秒）。设为 `0` 不自动隐藏。 |
| `contrastOpacity=64` | 选区外压暗约 25%。设为 `0` 不压暗，`255` 全黑。 |
| `uiColor=#9CCFF5`、`contrastUiColor=#4F86C6` | 分别调整主题色、浅色界面中选中工具的强调色。 |
| `drawPixelateSize=20` | 每次截图的马赛克初始强度，范围 1 到 50。数值越大，方块越大。 |

同一项以 `sparkshot.ini` 为准。想让马赛克记住上次调的强度，可在 `drawPixelateSize=20` 行首加 `;`，让程序读取自动保存的值。

### 改预选和选区的边框

预选窗口和框选区域都在内侧描边，边框不会出现在成图中。颜色默认跟随主题色 `uiColor`。想单独改成橙色，可在 `[General]` 下写入 `selectionBorderColor=#FF8800`，或去掉示例中这行开头的 `;`。删掉这行即可恢复跟随主题色。

| 默认设置 | 调整效果 |
| --- | --- |
| `selectionBorderWidth=2` | 粗细可设为 1 到 12 个逻辑像素，会随 Windows 显示缩放调整。 |
| `selectionBorderOpacity=255` | 不透明度从 0 到 255。0 全透明，128 约半透明，255 完全不透明。 |

## 从源码构建

推荐使用 [包含依赖的源码包](https://github.com/EBG-bg/sparkshot/releases/download/v1.0.2/sparkshot-1.0.2-source.zip)。从 Git 仓库直接构建时，CMake 会联网获取三个固定版本的依赖。准备 Qt 6.9.3（MSVC 64 位，含 SVG、图像格式插件和翻译工具）、CMake 3.22 或更高版本及 Visual Studio C++ 构建工具。将 `QTDIR` 指向所用 Qt 的安装目录。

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
- 长截图交互参考[腾讯 ISUX 的 QQ 截图设计](https://developer.cloud.tencent.com/article/1465845)，滚动和拼接思路参考 [ShareX](https://github.com/ShareX/ShareX)、[eSearch](https://github.com/xushengfeng/eSearch)、[LumaShot](https://github.com/jimmgreen/LumaShot) 和 [EditHere](https://github.com/Inginnng/EditHere)。
- 部分框选交互参考 Christian Kaiser 的 [Lightscreen](https://github.com/ckaiser/Lightscreen) 和 Luca Gugelmann 的 KSnapshot。感谢 Mattia Basaglia、Felix Barz、KDAB、Qt 社区和图标作者。完整出处见 [第三方许可和鸣谢](THIRD_PARTY.md)。

欢迎通过 Issue 反馈问题，也欢迎提交让日常截图更简单的 PR。

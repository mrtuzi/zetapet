# 实现说明

## 实现要点

- **透明窗口**：`WS_EX_LAYERED` + 每帧 `UpdateLayeredWindow`，32bpp 预乘 alpha DIB。不用 `WS_EX_TRANSPARENT`（那会让窗口永远收不到点击），全透明像素由系统自动穿透命中测试。
- **角色**：全部由 GDI+ 图元现场绘制（椭圆、圆角饼、弧线描边），没有一张外部 PNG，所以是真正的单文件零依赖。
- **渲染表面**：`Surface` 结构（GDI+ bitmap + DIB 段 + 兼容 DC）把「逻辑绘制」和「屏幕位图」解耦。角色、菜单、气泡各持一个。
- **两套缩放比**：角色用 `g_scale = DPI × 用户档位`；菜单与文字用 `g_menuScale = g_uiScale = max(DPI, 1.0)`。
- **缩放的实现**：几何用 GDI+ world transform 一次放大；文字先重置变换再按物理字号画，否则会被插值放大而发虚。
- **拖动**：位置由 `WM_MOUSEMOVE` 直接 `SetWindowPos` 驱动，不等定时器；拖动期间 `WM_TIMER` 跳过整帧重绘（位置已经动了，再上传一遍 DIB 只会拖慢手感）。按下时立刻 `sync_timer()` 把定时器从空闲的 1000ms 切到 16ms，否则拖动要等一秒才动一下。
- **菜单定位**：先放光标右下 +6px，越界就翻到另一侧，最后夹进光标所在显示器的工作区。以前只有「越界整体平移」，贴近屏幕右下角时会漂到离光标很远的角落。
- **菜单错位修复（本轮）**：`text_wide_scaled` 原先内部用角色缩放 `g_scale` 定位文字、并在画完后把调用方的 world transform 改成了 `g_scale`。菜单自己用的是 `g_menuScale`，两者不等时整块菜单内容就缩到左上角。现在文字函数显式接收缩放参数，不再偷改调用方的变换。
- **中文**：源文件保持纯 ASCII。所有文案都写在 `src/strings.h` 里，形式是 UTF-8 字节转义，运行时 `MultiByteToWideChar(CP_UTF8)` 转 UTF-16。
- **tcc 的几个坑**：`windows.h` 不含 `MultiByteToWideChar` / `MONITORINFO` / `shellapi.h` / `gdiplus.h`；`user32.def` 是旧版，缺 `UpdateLayeredWindow` 和 `GetLastInputInfo`（都用 `GetProcAddress` 取）；`GdipSetSolidPenColor` 不存在（是 `GdipSetPenColor`）；`GdipLoadImageFromFile` 不存在（是 `GdipCreateBitmapFromFile`）；`#pragma comment(lib)` 是空操作。
- **版本信息**：没有 `rc.exe` / `windres`，`tcc file.res` 直接报 `unrecognized file type`。最终方案是同一个人用 tcc 编出来的 C 程序 `tools/mkres.c`：现场拼 VS_VERSIONINFO、把 ico 拆成 RT_ICON + RT_GROUP_ICON、组资源目录树、作为新 `.rsrc` 节追加进 PE，再回填 `NumberOfSections` / `SizeOfImage` / `DataDirectory[2]` / `CheckSum`。早期版本这一步用 Python 脚本做，但构建链多一个 Python 依赖对使用者不友好，已整体移植成 C（顺带修掉了两个真 bug：字符串值 `wValueLength` 少算了结尾 0，导致 Windows 读出来每个字符串短一个字符；以及 `VarFileInfo\Translation` 的 DWORD 高低字写反，导致 `.NET` 的 `FileVersionInfo` 整块读不出来）。头部空间不足时整体后移一个文件对齐，遇到证书表则拒绝执行、不动文件。
- **DPI**：进程内调 `SetProcessDPIAware()`，所有坐标统一按物理像素。


## 持久化与系统集成

| 项 | 行为 |
|---|---|
| 配置文件 | 程序目录下的 `deskpet.ini`（与 `deskpet.exe` 同目录），键 `skin / scale_pct / rest / rest_min / x / y`，每条提醒另占 `rem<N>_used / _en / _rep / _y / _m / _d / _w / _h / _mi / _s / _txt` |
| 写入 | 退出时保存；自己 `fopen`/`fprintf` 写，不用 `WritePrivateProfileStringA`（那个 API 有进程级缓存，不 flush 时文件根本不落盘） |
| 读取 | 启动时读回皮肤、缩放、位置、久坐开关；自己逐行解析，不用 `GetPrivateProfileIntA`（相对路径会跑去 Windows 目录找） |
| 开机自启 | `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` 下的值 `ZetaPet`，菜单里可开关；启动时若已开自启，会自动把注册表路径校正成当前 exe 的绝对路径（exe 被移动/换目录后旧失效项可自愈） |
| 多显示器 | 位置和菜单都用「光标所在显示器的工作区」计算（`GetProcAddress` 取 `MonitorFromPoint` / `GetMonitorInfoA`，tcc 头里没有 `MONITORINFO`） |
| 空闲降频 | 没有任何动画/气泡/拖拽时，冻结呼吸并把定时器从 40ms 降到 1000ms |
| 久坐提醒 | 档位可选 30 / 45 / 60 / 90 分钟，菜单里循环切换；到点需检测到键鼠活动（`GetLastInputInfo` 动态取值，tcc 的 `user32.def` 缺这个导出） |
| 便笺内容 | 程序目录下的 `note.txt`，多条按 `===NOTE===` 分块，最多 20 条；位置存 ini 的 `note_x / note_y` |


## 文字层：固定 14 号，不随角色缩放

这是本轮改动的核心之一。角色缩到 25% 时整块只有 90×105 像素，如果文字跟着缩，就只剩 4.5px，完全看不清。所以：

- `g_uiScale = max(DPI, 1.0)`，`g_fontUi = 14 * g_uiScale`（本机 150% → 21px）。
- 菜单和气泡都用 `text_at(..., g_menuScale)` / `text_phys` 按物理像素绘制，**与 `g_scale` 无关**。
- 气泡现在是**独立分层窗口**（`ZetaPetBubbleWindow`，`WS_EX_LAYERED|TOPMOST|TOOLWINDOW|NOACTIVATE`，点击穿透），按物理尺寸建 Surface，贴在角色上方居中，上方放不下就落到下方，最后夹进虚拟桌面。宽度用 `GdipMeasureString` 实测（私有 1×1 画布，避免污染角色/菜单的 world transform）。


## 扩展点

加功能不用动主消息循环，两个口子：

```c
/* 菜单里自动多一行, 点击走自己的回调 */
pet_register_cmd(IDM_EXT_BASE + 0, "记事本", open_notes);

/* 面板 / 小游戏窗口: 工厂建骨架, 内容自己画 */
HWND w = pet_panel_create("ZetaNotesWindow", 320, 240, notes_proc);
```

- 扩展命令 id 必须 ≥ `IDM_EXT_BASE`（1100），最多 8 个；`run_menu_command` 遇到扩展 id 就查表调用，不进 switch。
- 菜单高度由 `menu_height()` 按实际行数算，所以注册/注销一个扩展项，菜单自动变高变矮（`MENU_H` 只是默认值）。
- `pet_panel_create` 建的是分层、置顶、不进任务栏、不抢焦点的弹出窗（和气泡同款样式），内容仍要自己绘制（`Surface` + GDI+），工厂只管窗口骨架。
- `--diag` 有专门一项回归：注册测试命令后断言「行数 +1、高度 +32、surface 跟着变高、回调被调用」。


## 应用图标

`src/deskpet.ico` 里是同一个机器人头（白圆头 + 深蓝面罩 + 青色眼 + 橙色天线球）的四个尺寸 256/48/32/16，仓库里直接带着成品；要换图标用任意工具导出同名多尺寸 ico 覆盖即可，构建时会自动读它。`tools/mkres.c` 把图标连同 VERSIONINFO 一起注入 `.rsrc` 节（RT_ICON × 4 + RT_GROUP_ICON id 101），窗口类与托盘优先 `LoadImage` 资源图标，注入失败回退到程序自绘的 32px 托盘图标。


## 文件

```
deskpet-c/                    （只留源码 + 运行/构建必需）
├─ deskpet.exe            产物（约 202 KB，x86_64，含 VERSIONINFO）
├─ build.bat              编译 + 注入版本信息与图标
├─ README.md              本文件
├─ src/
│  ├─ main.c              全部逻辑：绘制、皮肤、动画、交互、菜单、气泡、托盘、提醒、快捷、配置、诊断
│  ├─ strings.h           中文文案的 ASCII 安全转义（直接改这里）
│  ├─ gp_flat.h           手写的 GDI+ flat API 声明（tcc 没有 gdiplus.h）
│  └─ deskpet.ico         应用图标（4 尺寸，换图标时覆盖它即可）
└─ tools/                 构建链只有一个 C 程序 + 一个出图脚本 + 随仓库带的编译器
   ├─ mkres.c             PE 资源注入器：VERSIONINFO + 图标 → .rsrc 节
   ├─ make_demo_gif.py    把取证 BMP 拼成 README 配图（仅出图用，构建不需要）
   └─ tcc/                tcc 0.9.27 原样附带：tcc64.exe / tcc32.exe / libtcc.dll + include + lib（LGPL 2.1）
```

`tools/tcc/` 是刻意进仓库的：目标就是「clone 下来一行 `build.bat` 就能出 exe」，让使用者不必为了编译一个 400 KB 的桌宠去装 Visual Studio 或者满世界找 tcc。两个编译器版本（i386 / x86_64）各 20 KB 和 156 KB，大头是 tcc 自带的 include（1.1 MB，tcc 不吃系统头文件）。`tcc32.exe` 运行时依赖同目录的 `libtcc.dll`，所以这三个文件要放一起、不要单独搬走。

工程目录**不保留**预览图、历史备份、审计文档和取证脚本（都在本地归档里，不进仓库）。要重新出图时跑一次诊断模式即可。

加一组配色：在 `src/main.c` 的 `SKINS[]` 里加一行八个颜色，把 `SKIN_COUNT` 改成新数量，再在 `M_LOOK` / `SKIN_NAMES` 各加一项。绘制代码不用改。

预览转换：`--menushot` / `--frameshot` / `--qpshot` / `--remshot` 都会在根目录落 *.bmp，属于中间产物，看完即删（工程目录不保留）。README 用的 `docs/images/*.gif|png` 由 `python tools\make_demo_gif.py` 一键从这些 BMP 生成，脚本自己处理 32bpp 预乘 alpha，不需要另装 PIL 之外的依赖。

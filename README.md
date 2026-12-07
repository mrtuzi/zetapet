# 泽塔桌宠 ZetaPet

纯 C + Win32 + GDI+ 写的 Windows 桌面宠物：**单个 exe，零运行时依赖，画面全部现场绘制**（没有一张外部图片、不依赖 .NET / Python / 任何 DLL）。

![动作演示：待机呼吸、点击招手、空闲小动作、打哈欠](docs/images/demo-pet.gif)

- 单文件约 **390 KB**（x86_64，含图标与 VERSIONINFO），双击即用
- 全部图形由 GDI+ 图元实时画出来，四套配色共用同一套几何与动作
- 配置只落在 exe 同目录（`deskpet.ini` / `apps.ini` / `note.txt`），删掉目录即干净
- 内置 **11 款小游戏**，全部跟着当前皮肤换色

## 功能一览

![右键菜单、定时提醒、快捷管理](docs/images/features.png)

| 能力 | 说明 |
|---|---|
| 交互 | 左键点击压缩回弹 + 气泡台词；滚轮 **25%–220%** 缩放（叠加系统 DPI）；按住左键拖动，松手靠屏幕边 12px 自动吸附 |
| 自主行为 | 拖到桌面空白处放**竹蜻蜓**起飞；拖到屏幕左右边缘会**沿墙往上爬**；空闲时自己走去角落**充电**（钻石闪电 + 核心呼吸） |
| 右键菜单 | 主列常驻 + 鼠标悬停 320ms 级联展开子列，一个窗口画两列，不闪不跳 |
| 定时提醒 | 单次 / 每天 / 每周（**星期可多选**）/ 每月 / 每小时 / 每年；到点气泡 + 屏幕右下角常驻卡片；列表只显示标题 |
| 快捷启动 | 把 exe / lnk 拖到桌宠或管理面板就进菜单，支持分类、上下排序，存 `apps.ini` |
| 便笺 | 双击角色打开，暖黄便利贴样式，多条记录 |
| 外观 | 白瓷 / 夜幕 / 奶油 / 薄荷 四组配色 |
| 托盘与老板键 | 托盘左键隐藏显示、右键同一套菜单；`Ctrl+Alt+H` 一键隐藏 |
| 开机自启 | 菜单开关，写 `HKCU\...\Run`，启动时自动校正失效的旧路径 |

![四套配色](docs/images/skins.png)

## 下载与运行

1. 到 **Releases** 下载 `ZetaPet-v1.0.0-win64.zip`（内含 `deskpet.exe` + 说明 + 许可），或自己编译（见下）
2. 放进任意**非受保护目录**（例如 `D:\Tools\ZetaPet\`），双击运行
3. 首次运行会被 SmartScreen 拦一下：**更多信息 → 仍要运行**。本项目没有做代码签名，这一步无法避免
4. 右键菜单 → 设置 → 开机自启

> ⚠️ 配置写在 **exe 同目录**。放在 `C:\Program Files\` 之类需要管理员权限的目录时，ini 会写不进去（表现为设置重启后全丢）。绿色软件请放在用户目录或 D 盘。

## 从源码构建

```
build.bat         :: 64 位（默认）
build.bat 32      :: 32 位
```

**克隆下来就能编，一个东西都不用装**：编译器已经放在 `tools\tcc\`（`tcc64.exe` / `tcc32.exe` + 它自己的 include 与 lib，共 1.4 MB），不需要 Python、不需要 Windows SDK、不需要资源编译器、不需要联网下载。

三步，全在 bat 里：

1. `tools\tcc\tcc64.exe -o tools\mkres.exe tools\mkres.c` 编出资源注入器（它自己也是纯 C）
2. 同一个编译器编 `src\main.c` → `deskpet.exe`（64 位 399 872 字节 / 32 位 347 648 字节）
3. `tools\mkres.exe deskpet.exe src\deskpet.ico` 把 VERSIONINFO 与图标作为 `.rsrc` 节追加进 PE

第 3 步之所以存在：tcc 既没有 `rc.exe` 也不认 `.res`，所以资源只能在链接后补进去——`mkres.c` 现场拼 VS_VERSIONINFO、把 ico 拆成 RT_ICON、组资源目录树、追加一节并回填 `NumberOfSections` / `SizeOfImage` / `DataDirectory[2]`。

想要的换编译器也行：`build.bat` 按「环境变量 `TCC` → `tools\tcc\` 里按架构挑 → `PATH` 里的 `tcc.exe`」的顺序找，设了 `TCC` 就优先用你的。

手动编译（不含版本块与图标）：

```
tools\tcc\tcc64.exe -mwindows src\main.c -Isrc -lgdi32 -luser32 -lgdiplus -lshell32 -ladvapi32 -o deskpet.exe
```

- 必须链接 `-ladvapi32`，否则开机自启用的注册表 API 会报 undefined symbol
- **x64 tcc 有个绘制缺陷**：多参数 GDI+ 调用的 float 实参不能写成表达式或嵌套调用，否则值会传错寄存器、部件错位。所有实参先落局部变量再传，细节见 [docs/pitfalls.md](docs/pitfalls.md)

## 已知限制

- 没有代码签名，首次运行必被 SmartScreen 拦；杀软误报未在干净机器上验证过
- 版本块完整可读：`GetFileVersionInfo`、资源管理器属性页、`.NET` 的 `FileVersionInfo` 都能读出 `1.0.0.0` 与公司/产品名；只是没有代码签名
- 提醒精度约 1 秒（判断挂在定时器上，静止态 1fps）
- 提醒只走桌宠气泡 + 屏内卡片，没有系统通知、没有声音；老板键隐藏时看不到
- 菜单不支持键盘操作（提醒面板支持 Esc）
- 「白瓷」在纯白背景上对比度偏低，想要抓眼请切「夜幕」或「薄荷」
- 气泡文案超长时不做换行（宽度只测一次）
- 菜单点外部关闭会吃掉那次点击（`SetCapture` 的代价）；扩展点注册后要到下次启动才清空，不支持热插拔

## 文档

| 文档 | 内容 |
|---|---|
| [docs/features.md](docs/features.md) | 功能与用法：菜单级联、定时提醒、便笺、快捷页、自主行为 |
| [docs/appearance.md](docs/appearance.md) | 造型与四组配色、浮空机形态、每个交互动作的取样点 |
| [docs/games.md](docs/games.md) | 11 款小游戏的规则、关卡与操作 |
| [docs/design.md](docs/design.md) | 实现说明：分层窗口、持久化、文字层、扩展点、文件清单 |
| [docs/pitfalls.md](docs/pitfalls.md) | 踩过的坑：GDI+ 居中描边、tcc 传参、预乘 alpha |
| [docs/testing.md](docs/testing.md) | 自带诊断模式与全部断言（`--diag` / `--gametest` / `--frameshot` …） |
| [docs/changelog.md](docs/changelog.md) | 开发日志：从炸砖块到挪车推倒重做的过程记录 |

## 目录结构

```
deskpet/                 1.6 MB 的仓库，克隆下来就能编
├─ build.bat             编译 + 注入版本信息与图标（build.bat 32 出 32 位）
├─ src/
│  ├─ main.c             全部逻辑：绘制、皮肤、动画、交互、菜单、气泡、托盘、提醒、快捷、配置、诊断
│  ├─ strings.h          中文文案的 ASCII 安全转义（直接改这里）
│  ├─ gp_flat.h          手写的 GDI+ flat API 声明（tcc 没有 gdiplus.h）
│  └─ deskpet.ico        应用图标（4 尺寸，换图标时用任意工具导出同名 ico 即可）
├─ tools/
│  ├─ mkres.c            C 源码的 PE 资源注入器（build.bat 第一步编它）
│  ├─ make_demo_gif.py   README 配图：把取证 BMP 拼成 gif / png（只有出图才用 Python）
│  └─ tcc/               随仓库带的编译器：tcc64.exe / tcc32.exe + include + lib（LGPL 2.1，见其 README.txt）
└─ docs/                 文档与配图（images/ 下是 README 用的图）
```

README 里的动图与对比图都是真机渲染结果，不是手绘示意图：先跑 `deskpet.exe --frameshot` / `--menushot` / `--remshot` / `--qpshot` 出 32bpp 取证 BMP，再由 `python tools\make_demo_gif.py` 一键拼成 `docs/images/*`。

## 许可

ZetaPet 本体是 [MIT](LICENSE)：用、改、二次分发、商用都可以，保留版权声明即可。

`tools/tcc/` 里随仓库附带的 Tiny C Compiler 是 **LGPL 2.1**（原样分发、未经修改、与本项目不构成链接关系），许可见 `tools/tcc/COPYING.LIB`，上游是 <https://bellard.org/tcc/>。

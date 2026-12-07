# 测试与验证

## 已验证（有证据）

全部由程序自带诊断模式产出，不占用用户鼠标键盘。

| 项 | 证据 |
|---|---|
| tcc 编译 | `build.bat` 退出码 0，`deskpet.exe` 109,568 字节（x86_64 + VERSIONINFO） |
| 渲染管线（150%） | `--selftest` → `dpi_scale=1.50 render_scale=1.50 surface=360x420 drawn_pixels=46288 opaque_pixels=44920 total=151200 RESULT=PASS` |
| 滚轮放大 / 缩小 | `--diag` → `wheel_up: 1.00 -> 1.05 scale=1.57 win=378x441 OK` / `wheel_down: ... -> 1.00 scale=1.50 win=360x420 OK` |
| 25% 下限 | `--diag` → `zoom_min: user=0.25 scale=0.38 win=90x105 menu=237x615 OK` |
| 右键弹菜单 + 命中 + 执行 | `--diag` → `menu_hover: idx=0`、`menu_group: page=1 rows 7->6 visible=yes OK`、`menu_click: anim 0 -> 1 bubble 0 -> 1 menu_visible=no OK` |
| 菜单分组 | `--diag` → `menu_pages: main=7 act=6 look=5 remind=4 set=4 OK` |
| 定时提醒 | `--diag` → `rem_parse: date=1/0 time=1/0 OK`、`rem_fire: fired=1 same_sec=0 enabled=0 OK`、`rem_week: fri=1 sat=0 mon=1 tue=0 mask=0x15 OK`（周一+周三+周五多选）、`rem_persist: count=1 txt_ok=1 OK` |
| 提醒面板尺寸跟着条数 | `--diag` → `rem_panel: size=450x546 lines=1 need=546 OK`、`rem_rows6: rows=6 client_h=711 hint_y=669 last_y=624 OK`（6 条时最后一行仍在提示行上方） |
| 日期/时间分段调值 | `--diag` → `rem_seg: time=10:30:00 date=2026-12-13 OK`（只改被选中的那一段） |
| 改一条不新增 | `--diag` → `rem_edit: slot=0 count 6->6 time=08:00:00 text=edited OK`（回填后在原槽覆盖） |
| 删除确认态布局 | `--remshot` → `confirm_yes=282,494,69x27 confirm_no=357,494,69x27 fit=OK` |
| 缩放后菜单不错位 | `--diag` → `menu_after_zoom: cursor=715,667 menu_rect=721,673,958,1000 expect=721,673 w=237x327 OK`（窗口 rect 与 `g_menuX/Y` 一致，尺寸等于 surface） |
| 右下角翻向 | `--diag` → `menu_corner: cursor=2067,1291 rect=1824,670,2061,1285 ... work=0,0,2160x1380 OK`（完全落在工作区内） |
| 久坐提醒 | `--diag` → `rest_reminder: anim=2 bubble=1 count=1 OK` |
| 久坐档位循环 | `--diag` → `rest_tier: idx 0 -> 1 (45 min) OK` / `rest_tier_off: on=0 idx=1 OK` |
| 扩展点 | `--diag` → `ext_cmd: rows 7->9 height 218->260 OK` / `ext_run: hits=1 OK` / `ext_menu: surface=237x390 expect_h=390 OK` |
| 拖动跟手 | `--diag` → `idle_timer: 1000ms` / `drag_timer: 16ms` / `drag_follow: x 111 -> 203 rect=203,302 OK` |
| 单帧性能 | `--bench` → `render_per_frame=1.57ms present_per_frame=0.25ms total=1.82ms`（360×420） |
| 配置往返 | `--diag` → `config_roundtrip: skin=2 scale=0.55 x=111 y=222 OK`（写临时路径，不碰用户配置） |
| 版本信息 | Win32 `VerQueryValue` → `CompanyName=ZetaPet`、`ProductName=ZetaPet Desktop Pet`、`FileVersion=1.0.0.0`、`OriginalFilename=deskpet.exe` |
| 三套皮肤 | `--menushot` 导出 `pet-skin1..3.bmp`，`preview/preview-*.png` 即其合成结果 |
| 提醒面板 | `--remshot` → `panel=450x546 printwindow=1 rows=2`，`preview/preview-reminder.png` |
| 菜单 hover 级联 | `--diag` → `menu_group: page=1 subrows 0->4 side=1 win=322x282 visible=yes OK`（贴右边界时子列整列翻到左边，双列宽 322）|
| 点第二列真触发 | `--diag` → `menu_click: anim 0 -> 1 bubble 0 -> 1 menu_visible=no OK`（坐标按翻边方向算，落在子列第一项）|
| 快捷页探测 | `--diag` → `quick_probe: new=4 app=4 rows=9 ... wps=1 OK`、`app_winword: target_is_wps=1`（本机 WPS 占住了 winword/excel 的 App Paths，菜单显示成「打开 WPS 文字/表格」）|
| 新建文件真的落盘 | `--quicktest` → `new0 .docx: CREATED 新建Word文档.docx`、`new1 .xlsx: CREATED 新建Excel表格.xlsx`、`new2 .pptx: skip/fail`（本机没有 PowerPoint/WPS 演示，该项不进菜单）；包校验 docx 1369B / xlsx 2184B，合法 zip、部件齐全、XML 可解析 |
| 自定义快捷 + 分类 | `--diag` → `apps_probe: cust=2 grp=2 rows=12 sep_wps_dup=0 custpage=OK OK`、`apps_page: grp0_cmd=1040 -> page=100 OK` |
| 管理面板 | `--qpshot` → `panel=500x338 printwindow=1 rows=5 grp=3 icons=4/5`（4 个图标取自真实 exe，VS Code 未装所以取不到，符合预期）|
| 图标透明（无黑底） | `--menushot` → `preview/menu-cat.png`：记事本 / 计算器 / 画图 / cmd / PowerShell / 资源管理器 / 注册表 / 任务管理器 8 个图标全部透明，无黑色方块 |
| 子列向上长、底对齐 | `--menushot` → `preview/menu-cat.png`（10 行子列 vs 9 行主列，窗口 322×336，主列下移后两列底边齐平）、`preview/menu-quick2.png`（17 行子列 vs 9 行主列，窗口 322×516）|
| 折叠 | `apps_probe: cust=2 grp=2 rows=7`（去掉新建入口后 9 → 7 行）；`preview/menu-more.png` 是「更多 (2)」子页 |
| 切子列不闪 | `--diag` → `menu_noflash: switch_sublist ulw_frames=1 expect=1 OK`、`menu_noflash2: … =1 expect=1 OK`（每次切子列只有一次 UpdateLayeredWindow 上屏）|
| 成绩记录 | `--gametest` → `rec_rules: tetris=800/42/95 soko=30/60 OK`（低分不覆盖、通关才记步数/时间）、`rec_persist: … OK`（ini 往返）、`rec_once: score=1234 done=1 OK`（一局只结一次账）、`rec_flush: saved=4321 OK`（实时分数脏标记落盘） |
| 三消无限 + 2048 撤销 | `--gametest` → `mt_infinite: lv=8 target=0 maxmoves=0 lvc=9 OK`、`undo_2048: any_move=1 restored=1 moves=0 OK`（撤回到上一步、连撤无效） |
| 首版交互 | 用户验收：右键菜单、托盘、老板键、拖拽 均通过 |
| 滚轮缩放 | 用户验收：滚动放大成功 |

诊断模式：

```
deskpet.exe --selftest    # GDI+ 初始化 + 渲染一帧，统计 alpha 像素，写 selftest.txt
deskpet.exe --diag        # 断言回归：滚轮 / 25% 下限 / 菜单对齐与分组 / 右下角翻向 / 久坐 / 提醒 / 跳秒补触发 / 分段调值 / 拖动 / 配置往返 / 面板拉起与重排 / 自主行为状态机 / 便笺
deskpet.exe --menushot    # 导出四组配色 + 菜单渲染缓冲（pet-skin1..4.bmp / menu-*.bmp）
deskpet.exe --frameshot   # 动作取样帧：frame/micro/wave/yawn/fw/fb/ft + doze.bmp + look.bmp
deskpet.exe --align       # 缩放后菜单对齐取证：窗口抓屏 + 菜单 surface 各存一张 bmp
deskpet.exe --bench       # 性能基线：分别量绘制一帧、上传一帧的耗时，写 bench.txt
deskpet.exe --remshot     # 提醒面板取证：PrintWindow 抓客户区存 reminder.bmp，写 remshot.txt
deskpet.exe --quicktest  # 快捷页取证：真建一遍 docx/xlsx/txt/md，路径写 quicktest.txt（文件留在桌面，自己删）
deskpet.exe --qpshot     # 快捷管理面板取证：造 5 条示例(两个分类), PrintWindow 抓图存 quick-panel.bmp, 参数写 qpshot.txt
deskpet.exe --gameshot   # 小游戏取证：八款各开一次窗口, PrintWindow 抓客户区存 game-1..8.bmp (另加 game-7-pow / game-7-fx / game-7-drop / game-soko8 / game-pipe6 / game-8-play / game-8-lv8 / game-8-item / game-8-stress), 写 gameshot.txt 并实测扫雷与三消重绘耗时
deskpet.exe --gametest   # 小游戏交互断言：39 条(含扫雷 16×30/99 雷、快翻、推箱子 8 关、水管 6 关尺寸与可解性、下一关按钮、三消拖动换位/四连出火焰/五连出变色/红火焰一线 9 格/蓝守卫 5×5/两枚挨着互触 30 格/交叉出丰收/长边进阶守卫/绿丰收同色全收/橙时间倒拨 3 步/黄财富 +800/紫礼物送 2 枚/白变色改 6 颗/收满过关/步数用尽、俄罗斯方块块合法/转四圈回原形/落底不越界/满行必消/盘满判负、连连看每关有解/直连/两拐/真消/不同图案不消、成绩规则与落盘/只记一次/实时落盘、无限模式、2048 撤销), 另打印 8 关自动试跑成功率, 写 gametest.txt
```

诊断模式**不会**写用户真实配置（`g_diagMode` 保护）；`--diag` 里的落盘验证走临时 ini，跑完自己删掉。

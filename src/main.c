/*
 * 泽塔桌宠 - 纯 C + Win32 + GDI+ 桌面宠物
 * 编译: tcc -mwindows src\main.c -Isrc -lgdi32 -luser32 \
 *        -l"C:\Windows\SysWOW64\gdiplus.dll" -l"C:\Windows\SysWOW64\shell32.dll" -o deskpet.exe
 *
 * 透明窗口用 UpdateLayeredWindow 逐像素 alpha, 不依赖任何图片资源,
 * 角色由 GDI+ 图元现场绘制, 因此整个程序只有一个 exe。
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

/* tcc 的 windows.h 里没有这条(DWM 换屏通知) */
#define WM_DPICHANGED 0x02E0

/* tcc 的头文件包里没带 winnls.h, 补一个系统代码页常量 */
#ifndef CP_ACP
#define CP_ACP 0
#endif

/* tcc 自带的头文件包里没有 shellapi.h, 这里自己声明; 链接照样走 shell32 */
HINSTANCE __stdcall ShellExecuteA(HWND hwnd, const char *op, const char *file,
                                  const char *params, const char *dir, int show);
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

#include "gp_flat.h"
#include "strings.h"

#define PET_W 240
#define PET_H 280
#define FOOT_Y 262.0f

#define MSG_TRAY (WM_APP + 1)
#define ID_HOTKEY 1

#define MENU_W 158
#define MENU_ROW_H 32
#define MENU_PAD 8
#define MENU_SEP_H 10
#define MENU_SUB_GAP 6        /* 主列与子列之间的缝 */
#define MENU_SUB_DELAY 320    /* hover 多久才展开下一级; 太短会一路扫开 */
#define MENU_TIMER_SUB 1

#define LP_X(v) ((int)(short)((v) & 0xFFFF))
#define LP_Y(v) ((int)(short)(((v) >> 16) & 0xFFFF))

#define IDM_CHARGE 1001
#define IDM_POLISH 1002
#define IDM_CALIBRATE 1003
#define IDM_SCAN 1004
#define IDM_HIDE 1010
#define IDM_ABOUT 1011
#define IDM_QUIT 1012
#define IDM_BIGGER 1013
#define IDM_SMALLER 1014
#define IDM_SKIN_BASE 1030     /* 1030..1033 = 第 1..4 套皮肤, 点哪个换哪个 */
#define IDM_REST 1016
#define IDM_AUTORUN 1017
#define IDM_NOTE 1018

/* 分组子菜单: 主菜单只放组入口, 组内才是具体命令, 菜单不再拖成一条长条 */
#define IDM_GROUP_ACT 1020
#define IDM_GROUP_LOOK 1021
#define IDM_GROUP_REMIND 1022
#define IDM_BACK 1023
#define IDM_TIMER 1024
#define IDM_GROUP_SET 1025
#define IDM_GROUP_QUICK 1026   /* 快捷: 新建常用文件 / 启动常用软件 */
#define IDM_GROUP_GAME 1027    /* 小游戏 */
#define IDM_GAME_BASE 1500     /* 1500.. = 小游戏, 顺序同 GAMES[] */

#define IDM_NEW_BASE 1200      /* 1200..1204 = 新建 docx/xlsx/pptx/txt/md */
#define IDM_APP_BASE 1220      /* 1220.. = 启动常用软件, +9 是记事本兜底 */
#define IDM_CUST_BASE 1300     /* 1300..+i = 自定义快捷项, 对应 g_cust[i] */
#define IDM_GRP_CUST_BASE 1040 /* 1040.. = 快捷页里的分类入口 */
#define IDM_MANAGE 1460        /* 打开快捷管理面板 */
#define IDM_GROUP_MORE 1051    /* 快捷页里的「更多 (N)」入口 */

#define MENU_PAGE_MAIN 0
#define MENU_PAGE_ACT 1
#define MENU_PAGE_LOOK 2
#define MENU_PAGE_REMIND 3
#define MENU_PAGE_SET 4
#define MENU_PAGE_QUICK 5
#define MENU_PAGE_CUST0 100    /* 100.. = 某个分类的子页(页号 = CUST0 + 分类序号) */
#define MENU_PAGE_GAME 6       /* 小游戏子页 */
#define MENU_PAGE_MORE 7       /* 折叠出来的「更多」子页 */

/* 扩展命令: 第三方功能从这里注册, 不必改主消息循环与菜单 switch */
#define IDM_EXT_BASE 1100
#define MAX_EXT_CMDS 8

/* 久坐提醒档位 */
#define REST_MIN_COUNT 4

/* 定时提醒: 单次 / 每天 / 每周 / 每月 */
#define MAX_REMINDERS 6
#define REM_TEXT_MAX 60
#define REM_REP_ONCE 0
#define REM_REP_DAILY 1
#define REM_REP_WEEKLY 2
#define REM_REP_MONTHLY 3
#define REM_REP_HOURLY 4
#define REM_REP_YEARLY 5
#define REM_REP_MAX 5

#define AUTORUN_KEY "Software\\Microsoft\\Windows\\CurrentVersion\\Run"

#ifndef SM_XVIRTUALSCREEN
#define SM_XVIRTUALSCREEN 76
#define SM_YVIRTUALSCREEN 77
#define SM_CXVIRTUALSCREEN 78
#define SM_CYVIRTUALSCREEN 79
#endif

#define C_WHITE 0xFFFFFFFFu
#define C_OUTLINE 0xFFDAECFFu
#define C_VISOR 0xFF0E1A33u
#define C_EYE 0xFF7FE3FFu
#define C_EYE_GLOW 0x307FE3FFu
#define C_CORE 0xFF9BD9FFu
#define C_CORE_GLOW 0x309FDDFFu
#define C_SHOULDER 0xFF46586Eu
#define C_LIMB 0xFFF3F8FFu
#define C_ANT 0xFF3D8BFFu
#define C_BUBBLE 0xF4FFFFFFu
#define C_TEXT 0xFF16233Au

/* tcc 没有 shellapi.h, 这里按 NOTIFYICONDATA_V2_SIZE 手写 */
typedef struct {
    DWORD cbSize;
    HWND hWnd;
    UINT uID;
    UINT uFlags;
    UINT uCallbackMessage;
    HICON hIcon;
    WCHAR szTip[64];
    DWORD dwState;
    DWORD dwStateMask;
    WCHAR szInfo[256];
    UINT uTimeout;
    WCHAR szInfoTitle[64];
    DWORD dwInfoFlags;
} PetNidW;

BOOL WINAPI Shell_NotifyIconW(DWORD dwMessage, PetNidW *pData);

#define NIM_ADD 0
#define NIM_DELETE 2
#define NIF_MESSAGE 1
#define NIF_ICON 2
#define NIF_TIP 4

/* tcc 的 windows.h 不含 winnls.h 内容, 手写所需的一项 */
#ifndef CP_UTF8
#define CP_UTF8 65001
#endif
int WINAPI MultiByteToWideChar(UINT codePage, DWORD flags, const char *src, int srcLen, WCHAR *dst, int dstLen);

/* tcc 自带的 user32.def 是旧版, 没有 UpdateLayeredWindow, 运行时取指针 */
typedef BOOL (WINAPI *PFN_ULW)(HWND, HDC, POINT *, SIZE *, HDC, POINT *, COLORREF, BLENDFUNCTION *, DWORD);
static PFN_ULW g_ulp = NULL;

/* UpdateLayeredWindow 没有"脏区"参数, 只有 Indirect 版有.
   tcc 头里没有这个结构, 自己按 winuser.h 的字段顺序补一份(32 位 40 字节) */
typedef struct {
    DWORD cbSize;
    HDC hdcDst;
    POINT *pptDst;
    SIZE *psize;
    HDC hdcSrc;
    POINT *pptSrc;
    COLORREF crKey;
    BLENDFUNCTION *pblend;
    DWORD dwFlags;
    RECT *prcDirty;
} ULWINFO;
typedef BOOL (WINAPI *PFN_ULWI)(HWND, const ULWINFO *);
static PFN_ULWI g_ulwi = NULL;

typedef struct {
    int w;
    int h;
    int stride;
    GpBitmap *bmp;
    GpGraphics *g;
    HDC dc;
    HBITMAP dib;
    BYTE *bits;
} Surface;

static Surface g_pet;
static Surface g_menuSfc;

static float g_dpiScale = 1.0f;
static float g_userScale = 1.0f;
static float g_scale = 1.0f;
static float g_menuScale = 1.0f;   /* 菜单按 DPI 固定, 不跟着角色缩小 */
static float g_uiScale = 1.0f;     /* UI 层(菜单/气泡/文字)统一按 DPI, 与角色缩放无关 */
static int g_winW = PET_W;
static int g_winH = PET_H;

static HWND g_hwnd = NULL;
static HWND g_menuWnd = NULL;
static ULONG_PTR g_token = 0;
static GpFont *g_font = NULL;
static GpFont *g_fontUi = NULL;   /* 14 号基准, 只随 DPI 放大, 绝不随角色缩放 */
static GpFontFamily *g_family = NULL;

static GpBrush *bWhite = NULL;
static GpBrush *bVisor = NULL;
static GpBrush *bShoulder = NULL;
static GpBrush *bEye = NULL;
static GpBrush *bBubble = NULL;
static GpBrush *bText = NULL;
static GpBrush *bGlow = NULL;
static GpBrush *bGround = NULL;     /* 脚下投影, 让人有落地感 */
static GpBrush *bHi = NULL;         /* 眼睛高光 / 头顶反光点 */
static GpBrush *bHiSoft = NULL;     /* 头顶大片柔光 */
static GpBrush *bInk = NULL;       /* 眼睛的近黑底色 */
static GpBrush *bLine = NULL;      /* 卡比风的描边色(按明暗自动取深/亮) */
static GpBrush *bHand = NULL;      /* 手的填充: 身体色掺一点皮肤亮色 */
static GpBrush *bRing = NULL;      /* 悬浮光圈(带透明度的临时色) */
static GpBrush *bAntBall = NULL;   /* 天线小球 */
static GpBrush *bMenuBg = NULL;
static GpBrush *bMenuHi = NULL;
static GpPen *penMenuEdge = NULL;
static GpPen *penMenuLine = NULL;
static GpPen *penAnt = NULL;
static GpPen *penCheck = NULL;    /* 菜单勾选标记 */
static GpBrush *bToastCard = NULL;   /* 提醒弹窗: 白卡 */
static GpBrush *bToastAccent = NULL; /* 提醒弹窗: 琥珀色竖条 */
static GpPen *penToastEdge = NULL;   /* 提醒弹窗: 浅蓝描边 */
static GpPen *penToastX = NULL;      /* 提醒弹窗: 右上角关闭叉 */
static GpPen *penBolt = NULL;     /* 充电闪电 */

/* ---- 扩展点: 外部功能注册自己的菜单命令, 不改主 switch ---- */
typedef struct PetExtCmd {
    int id;                  /* >= IDM_EXT_BASE, 唯一 */
    const char *label;       /* UTF-8 */
    void (*run)(void);
} PetExtCmd;

static PetExtCmd g_extCmds[MAX_EXT_CMDS];
static int g_extCount = 0;
static int g_extHits = 0;        /* 自检用: 扩展命令被调用次数 */

static HINSTANCE g_inst = NULL;

/* 一套配色: 壳 / 软边 / 屏幕 / 眼 / 手 / 耳片 / 光圈 / 天线.
   造型只有一种(浮空机), 换皮肤 = 换一组颜色, 几何完全共用. */
typedef struct {
    unsigned body;
    unsigned outline;
    unsigned visor;
    unsigned eye;
    unsigned limb;
    unsigned shoulder;
    unsigned core;
    unsigned ant;
} Skin;

#define SKIN_COUNT 4

static const Skin SKINS[SKIN_COUNT] = {
    /* 白瓷: 白壳 + 浅蓝软边 + 深蓝屏 + 冰蓝眼 + 橙天线 */
    { 0xFFFFFFFFu, 0xFF9BC0E0u, 0xFF0E1A33u, 0xFF7FE3FFu,
      0xFFF3F8FFu, 0xFFBBD3EAu, 0xFF9BD9FFu, 0xFFF59E42u },
    /* 夜幕: 深蓝壳 + 荧光青软边 + 更深的屏 + 荧光青眼 */
    { 0xFF2A3242u, 0xFF6FE0BAu, 0xFF0B1220u, 0xFF5DF5C4u,
      0xFF48546Cu, 0xFF1D2431u, 0xFF5DF5C4u, 0xFF5DF5C4u },
    /* 奶油: 奶油壳 + 驼色软边 + 深棕屏 + 琥珀眼 */
    { 0xFFF7EAD0u, 0xFF8C6A48u, 0xFF3A2C1Eu, 0xFFFFB44Au,
      0xFFEEDDBBu, 0xFFC9A87Eu, 0xFFFFC46Bu, 0xFFB4703Cu },
    /* 薄荷: 薄荷壳 + 深青软边 + 深墨屏 + 亮青眼 */
    { 0xFFDDF1E4u, 0xFF6FA98Cu, 0xFF10302Au, 0xFF6FF0C2u,
      0xFFF0FBF4u, 0xFFB9D8C6u, 0xFF8FE8C8u, 0xFF3E8E6Bu }
};

static int g_skin = 0;
/* 转身: 0=正面, ±1=背面. 现在恒为 0; 以后做转身动作只要驱动这个值 */
static float g_turn = 0.0f;

/* 眼神跟随: 瞳孔相对眼位的偏移(画布像素). 由 render_scene 每帧朝鼠标缓动 */
static float g_eyeDx = 0.0f;
static float g_eyeDy = 0.0f;
/* 打盹: 0=醒 1=睡. 系统空闲满 3 分钟起睡, 一动鼠标就醒 */
static float g_doze = 0.0f;

/* 屏幕符号: 屏幕上一次只讲一件事. 用几何画, 不依赖字体里有没有这个字形 */
#define SYM_NONE 0
#define SYM_EXCL 1   /* 感叹号: 提醒到点 */
#define SYM_Z    2   /* z: 打盹中 */
static int g_symKind = SYM_NONE;
static int g_symOn = 0;
static double g_symStart = 0.0;

/* ---- 配置 / 开机自启 / 久坐提醒 ---- */
static char g_cfgPath[MAX_PATH];
static char g_userCfg[MAX_PATH];   /* 用户真实配置路径, 自检模式用来保护它 */
static char g_notePath[MAX_PATH];  /* 便笺内容文件 */
static char g_userNote[MAX_PATH];
static int g_noteX = -99999, g_noteY = -99999;   /* 便笺窗口位置 */
static int g_diagMode = 0;
static int g_cfgPosValid = 0;
static int g_verbose = 0;          /* --verbose 时把调试日志写进 present.log */
static int g_restOn = 1;
static const int REST_MINUTES[REST_MIN_COUNT] = { 30, 45, 60, 90 };
static int g_restMinIdx = 1;                       /* 默认 45 分钟 */
static double g_restPeriod = 45 * 60.0;
static double g_nextRest = 0.0;
static int g_restCount = 0;
static int g_timerMs = 0;

/* ---- 小游戏成绩: 每款各存 最高分 / 最少步数 / 最快通关(秒), 0 = 还没记录 ----
   写进程序目录的 deskpet.ini(与 exe 同目录) */
#define GAME_REC_N 11                   /* 与 GAME_COUNT 一致 */
static int g_recScore[GAME_REC_N + 1];
static int g_recMoves[GAME_REC_N + 1];
static int g_recTime[GAME_REC_N + 1];
static int g_idle = 0;      /* 完全不动的状态: 冻结呼吸, 定时器降到 1fps */

static HICON g_trayIcon = NULL;
static int g_trayAdded = 0;

static int g_winX = 900;
static int g_winY = 560;
static int g_dragging = 0;
static int g_dragMoved = 0;
static POINT g_dragFrom;
static POINT g_winFrom;

static double g_animStart = 0.0;
static int g_animKind = 0;
static double g_pressStart = 0.0;
static int g_pressOn = 0;
static double g_nextBlink = 0.0;
static double g_blinkStart = 0.0;
static int g_blinkOn = 0;
static int g_microOn = 0;           /* 空闲微动画(摆臂/呼吸)进行中 */
static double g_microStart = 0.0;
static double g_nextMicro = 0.0;

/* ---- 自主行为: 让宠物不那么木讷 ----
   放到空白桌面 -> 竹蜻蜓起飞; 贴到左右边缘 -> 沿墙往上爬;
   不定时自己走去角落充电; 空闲时随机制造小动作 */
#define BEH_NONE    0
#define BEH_COPTER  1    /* 竹蜻蜓: 起飞-悬停-降落 */
#define BEH_CLIMB   2    /* 贴墙往上爬一段并留在墙上 */
#define BEH_WALKOUT 3    /* 走去充电 */
#define BEH_CHARGE  4    /* 充电中 */
#define BEH_WALKBACK 5   /* 充完走回原位 */
static int g_behKind = BEH_NONE;
static double g_behStart = 0.0;
static double g_nextIdleAct = 0.0;   /* 下次随机小动作时刻 */
static double g_nextCharge = 0.0;    /* 下次自主充电时刻 */
static int g_behTx = 0, g_behTy = 0; /* 充电行走目标(窗口左上) */
static int g_behHomeX = 0, g_behHomeY = 0;

static int g_bubbleOn = 0;
static double g_bubbleStart = 0.0;
static WCHAR g_bubbleText[96];

static const char *FB_TAP[3] = { S_FB_TAP_1, S_FB_TAP_2, S_FB_TAP_3 };
static const char *FB_CHARGE[3] = { S_FB_CHARGE_1, S_FB_CHARGE_2, S_FB_CHARGE_3 };
static const char *FB_POLISH[3] = { S_FB_POLISH_1, S_FB_POLISH_2, S_FB_POLISH_3 };
static const char *FB_CALIBRATE[3] = { S_FB_CALIBRATE_1, S_FB_CALIBRATE_2, S_FB_CALIBRATE_3 };
static const char *FB_SCAN[3] = { S_FB_SCAN_1, S_FB_SCAN_2, S_FB_SCAN_3 };
static const char *FB_REST[3] = { S_FB_REST_1, S_FB_REST_2, S_FB_REST_3 };
static const char *FB_COPTER[3] = { S_FB_COPTER_1, S_FB_COPTER_2, S_FB_COPTER_3 };
static const char *FB_CLIMB[3] = { S_FB_CLIMB_1, S_FB_CLIMB_2, S_FB_CLIMB_3 };
static const char *FB_WALK[3] = { S_FB_WALK_1, S_FB_WALK_2, S_FB_WALK_3 };

/* ---- 定时提醒 ---- */

typedef struct {
    int used;               /* 这一条是否在表里 */
    int enabled;
    int repeat;             /* REM_REP_* */
    int year;
    int month;
    int day;
    int week;               /* 1 = 周一 ... 7 = 周日 */
    int hour;
    int minute;
    int second;
    long long firedKey;     /* 已触发过的时间戳, 防止同一秒连触发 */
    char text[REM_TEXT_MAX];
} Reminder;

static Reminder g_rem[MAX_REMINDERS];
static int g_remCount = 0;
static int g_remOn = 0;     /* 有启用的提醒才需要每秒查表 */
static long long g_lastRemKey = 0;  /* 上次提醒检查的时刻 key, 0 = 尚未检查 */

static double now_sec(void)
{
    return (double)GetTickCount() / 1000.0;
}

/* ---- 配置: 一律落在程序(exe)同目录, 不写 %APPDATA% ---- */

/* 取 exe 所在目录(不带结尾反斜杠); 失败返回空串 */
static void exe_dir(char *dir, int cap)
{
    char exe[MAX_PATH];
    char *p;

    dir[0] = 0;
    exe[0] = 0;
    if (!GetModuleFileNameA(NULL, exe, MAX_PATH - 1)) return;
    lstrcpynA(dir, exe, cap);
    p = strrchr(dir, '\\');
    if (p) *p = 0;
}

/* 首次在程序目录落地时, 把旧版放在 %APPDATA%\ZetaPet 的配置平滑迁过来 */
static void config_migrate_legacy(const char *dir)
{
    char olddir[MAX_PATH];
    char oldf[MAX_PATH], newf[MAX_PATH];
    char appdata[MAX_PATH];
    const char *files[3] = { "deskpet.ini", "note.txt", "apps.ini" };
    int i;

    appdata[0] = 0;
    if (!GetEnvironmentVariableA("APPDATA", appdata, MAX_PATH - 1)) return;
    if (!appdata[0]) return;
    wsprintfA(olddir, "%s\\ZetaPet", appdata);
    for (i = 0; i < 3; i++) {
        wsprintfA(oldf, "%s\\%s", olddir, files[i]);
        wsprintfA(newf, "%s\\%s", dir, files[i]);
        if (GetFileAttributesA(newf) == INVALID_FILE_ATTRIBUTES &&
            GetFileAttributesA(oldf) != INVALID_FILE_ATTRIBUTES) {
            CopyFileA(oldf, newf, FALSE);
        }
    }
}

static void config_init(void)
{
    char dir[MAX_PATH];

    g_cfgPath[0] = 0;
    g_notePath[0] = 0;
    if (g_diagMode) {
        lstrcpynA(g_cfgPath, "diag-test.ini", MAX_PATH);
        lstrcpynA(g_userCfg, g_cfgPath, MAX_PATH);
        lstrcpynA(g_notePath, "diag-note.txt", MAX_PATH);   /* 自检不碰用户便笺 */
        lstrcpynA(g_userNote, g_notePath, MAX_PATH);
        return;
    }
    exe_dir(dir, MAX_PATH);
    if (!dir[0]) return;
    config_migrate_legacy(dir);
    wsprintfA(g_cfgPath, "%s\\deskpet.ini", dir);
    lstrcpynA(g_userCfg, g_cfgPath, MAX_PATH);
    wsprintfA(g_notePath, "%s\\note.txt", dir);
    lstrcpynA(g_userNote, g_notePath, MAX_PATH);
}

/* 读 ini: 自己解析, 不用 GetPrivateProfileInt —— 它对相对路径和缓存有怪癖 */
static int cfg_get_int(const char *key, int def)
{
    FILE *f;
    char line[128];
    int klen;
    int v;

    if (!g_cfgPath[0]) return def;
    f = fopen(g_cfgPath, "r");
    if (!f) return def;
    klen = (int)strlen(key);
    v = def;
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (strncmp(p, key, (size_t)klen) == 0 && p[klen] == '=') {
            v = atoi(p + klen + 1);
            break;
        }
    }
    fclose(f);
    return v;
}

static int cfg_get_str(const char *key, char *out, int cap)
{
    FILE *f;
    char line[192];
    char *p;
    int klen;
    int n;

    if (!g_cfgPath[0] || !out || cap <= 0) return 0;
    out[0] = 0;
    f = fopen(g_cfgPath, "r");
    if (!f) return 0;
    klen = (int)strlen(key);
    while (fgets(line, sizeof(line), f)) {
        p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (strncmp(p, key, (size_t)klen) != 0 || p[klen] != '=') continue;
        p += klen + 1;
        n = 0;
        while (*p && *p != '\r' && *p != '\n' && n < cap - 1) out[n++] = *p++;
        out[n] = 0;
        fclose(f);
        return 1;
    }
    fclose(f);
    return 0;
}

static void reminders_load(void);   /* 实现在提醒面板一节 */

static void config_load(void)
{
    int v;
    int i;
    char key[24];

    if (!g_cfgPath[0]) return;
    for (i = 1; i <= GAME_REC_N; i++) {
        sprintf(key, "gw%d_score", i);
        g_recScore[i] = cfg_get_int(key, 0);
        sprintf(key, "gw%d_moves", i);
        g_recMoves[i] = cfg_get_int(key, 0);
        sprintf(key, "gw%d_time", i);
        g_recTime[i] = cfg_get_int(key, 0);
    }
    if (cfg_get_int("rules_rush", 0) < 2) {
        /* 挪车换了规则, 旧成绩作废(10 = GAME_RUSH, 此处枚举还没定义) */
        g_recScore[10] = 0;
        g_recMoves[10] = 0;
        g_recTime[10] = 0;
    }
    v = cfg_get_int("skin", 0);
    if (v < 0 || v >= SKIN_COUNT) v = 0;
    g_skin = v;
    v = cfg_get_int("scale_pct", 100);
    if (v < 25) v = 25;
    if (v > 220) v = 220;
    g_userScale = (float)v / 100.0f;
    g_restOn = (cfg_get_int("rest", 1) != 0);
    v = cfg_get_int("rest_min", 45);
    if (v == 30) g_restMinIdx = 0;
    else if (v == 45) g_restMinIdx = 1;
    else if (v == 60) g_restMinIdx = 2;
    else if (v == 90) g_restMinIdx = 3;
    else g_restMinIdx = 1;
    g_restPeriod = (double)REST_MINUTES[g_restMinIdx] * 60.0;
    g_noteX = cfg_get_int("note_x", -99999);
    g_noteY = cfg_get_int("note_y", -99999);
    reminders_load();
    v = cfg_get_int("x", -99999);
    if (v == -99999) return;
    g_winX = v;
    g_winY = cfg_get_int("y", -99999);
    if (g_winY == -99999) return;
    g_cfgPosValid = 1;
}

static void config_save(void)
{
    FILE *f;
    char key[32];
    int i;

    if (!g_cfgPath[0]) return;
    if (g_diagMode && lstrcmpiA(g_cfgPath, g_userCfg) == 0) return;   /* 自检模式不覆盖用户配置 */
    /* 自己写 ini: WritePrivateProfileString 有进程级缓存, 不 flush 就看不到文件 */
    f = fopen(g_cfgPath, "w");
    if (!f) return;
    fprintf(f, "[pet]\n");
    fprintf(f, "skin=%d\n", g_skin);
    fprintf(f, "scale_pct=%d\n", (int)(g_userScale * 100.0f + 0.5f));
    fprintf(f, "rest=%d\n", g_restOn);
    fprintf(f, "rest_min=%d\n", REST_MINUTES[g_restMinIdx]);
    fprintf(f, "x=%d\n", g_winX);
    fprintf(f, "y=%d\n", g_winY);
    fprintf(f, "note_x=%d\n", g_noteX);
    fprintf(f, "note_y=%d\n", g_noteY);
    fprintf(f, "rules_rush=2\n");
    for (i = 0; i < MAX_REMINDERS; i++) {
        if (!g_rem[i].used || !g_rem[i].text[0]) continue;
        fprintf(f, "rem%d_used=%d\n", i, g_rem[i].used);
        fprintf(f, "rem%d_en=%d\n", i, g_rem[i].enabled);
        fprintf(f, "rem%d_rep=%d\n", i, g_rem[i].repeat);
        fprintf(f, "rem%d_y=%d\n", i, g_rem[i].year);
        fprintf(f, "rem%d_m=%d\n", i, g_rem[i].month);
        fprintf(f, "rem%d_d=%d\n", i, g_rem[i].day);
        fprintf(f, "rem%d_w=%d\n", i, g_rem[i].week);
        fprintf(f, "rem%d_h=%d\n", i, g_rem[i].hour);
        fprintf(f, "rem%d_mi=%d\n", i, g_rem[i].minute);
        fprintf(f, "rem%d_s=%d\n", i, g_rem[i].second);
        sprintf(key, "rem%d_txt", i);
        fprintf(f, "%s=%s\n", key, g_rem[i].text);
    }
    for (i = 1; i <= GAME_REC_N; i++) {
        if (!g_recScore[i] && !g_recMoves[i] && !g_recTime[i]) continue;
        fprintf(f, "gw%d_score=%d\n", i, g_recScore[i]);
        fprintf(f, "gw%d_moves=%d\n", i, g_recMoves[i]);
        fprintf(f, "gw%d_time=%d\n", i, g_recTime[i]);
    }
    fclose(f);
}

/* ---- 开机自启: HKCU\...\Run 下的 ZetaPet 值 ---- */

static int autorun_get(void)
{
    HKEY k;
    char val[MAX_PATH + 8];
    DWORD cb;

    val[0] = 0;
    cb = sizeof(val) - 1;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, AUTORUN_KEY, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return 0;
    if (RegQueryValueExA(k, "ZetaPet", NULL, NULL, (LPBYTE)val, &cb) != ERROR_SUCCESS) val[0] = 0;
    RegCloseKey(k);
    return val[0] != 0;
}

static void autorun_set(int on)
{
    HKEY k;
    char path[MAX_PATH];
    char quoted[MAX_PATH + 4];

    if (RegOpenKeyExA(HKEY_CURRENT_USER, AUTORUN_KEY, 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS) return;
    if (on) {
        path[0] = 0;
        GetModuleFileNameA(NULL, path, MAX_PATH - 1);
        wsprintfA(quoted, "\"%s\"", path);         /* 路径可能带空格, 必须加引号 */
        RegSetValueExA(k, "ZetaPet", 0, REG_SZ, (const BYTE *)quoted, (DWORD)lstrlenA(quoted) + 1);
    } else {
        RegDeleteValueA(k, "ZetaPet");
    }
    RegCloseKey(k);
}

/* 启动时校正自启项: 若已开, 把路径刷新成当前 exe 的绝对路径。
   解决 exe 被移动/换目录后, 旧自启项还指向失效路径、重启起不来的问题。 */
static void autorun_refresh(void)
{
    HKEY k;
    char val[MAX_PATH + 8];
    char path[MAX_PATH];
    char quoted[MAX_PATH + 4];
    DWORD cb;
    char *p;
    int changed;

    val[0] = 0;
    cb = sizeof(val) - 1;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, AUTORUN_KEY, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return;
    if (RegQueryValueExA(k, "ZetaPet", NULL, NULL, (LPBYTE)val, &cb) != ERROR_SUCCESS) {
        RegCloseKey(k);
        return;                                     /* 本来就没开自启, 不动 */
    }
    RegCloseKey(k);
    if (!val[0]) return;

    path[0] = 0;
    GetModuleFileNameA(NULL, path, MAX_PATH - 1);
    wsprintfA(quoted, "\"%s\"", path);
    changed = (lstrcmpA(val, quoted) != 0);
    if (!changed) {                                 /* 旧路径文件已不存在也要刷新 */
        char old[MAX_PATH];
        lstrcpynA(old, val, MAX_PATH);
        p = old;
        if (*p == '"') { p++; p[lstrlenA(p) - 1] = 0; }
        changed = (GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES);
    }
    if (changed) autorun_set(1);
}

/* ---- 多显示器: 一律以虚拟桌面为边界 ---- */

static void get_virtual_rect(int *vx, int *vy, int *vw, int *vh)
{
    *vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    *vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    *vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    *vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
}

/* 光标所在那块屏的"工作区"(扣掉任务栏)。tcc 的头里没有 MONITORINFO, 自己排一次 */
typedef struct {
    DWORD cbSize;
    RECT rcMonitor;
    RECT rcWork;
    DWORD dwFlags;
} PetMonitorInfo;

typedef HMONITOR (WINAPI *PFN_MFP)(POINT pt, DWORD flags);
typedef BOOL (WINAPI *PFN_GMI)(HMONITOR mon, PetMonitorInfo *mi);

static int work_rect_at(int x, int y, int *vx, int *vy, int *vw, int *vh)
{
    static PFN_MFP mfp = NULL;
    static PFN_GMI gmi = NULL;
    static int tried = 0;
    HMONITOR mon;
    PetMonitorInfo mi;
    POINT pt;

    if (!tried) {
        tried = 1;
        mfp = (PFN_MFP)GetProcAddress(GetModuleHandleA("user32.dll"), "MonitorFromPoint");
        gmi = (PFN_GMI)GetProcAddress(GetModuleHandleA("user32.dll"), "GetMonitorInfoA");
    }
    if (!mfp || !gmi) return 0;
    pt.x = x;
    pt.y = y;
    mon = mfp(pt, 2);   /* MONITOR_DEFAULTTONEAREST */
    if (!mon) return 0;
    memset(&mi, 0, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (!gmi(mon, &mi)) return 0;
    *vx = (int)mi.rcWork.left;
    *vy = (int)mi.rcWork.top;
    *vw = (int)(mi.rcWork.right - mi.rcWork.left);
    *vh = (int)(mi.rcWork.bottom - mi.rcWork.top);
    if (*vw <= 0 || *vh <= 0) return 0;
    return 1;
}

/* ---- 用户是否还在电脑前(2 分钟内有键鼠输入) ---- */

typedef BOOL (WINAPI *PFN_GLII)(LASTINPUTINFO *);

static int user_active(void)
{
    static PFN_GLII pfn = NULL;
    LASTINPUTINFO li;

    if (!pfn) {
        pfn = (PFN_GLII)GetProcAddress(GetModuleHandleA("user32.dll"), "GetLastInputInfo");
        if (!pfn) return 1;
    }
    li.cbSize = sizeof(li);
    li.dwTime = 0;
    if (!pfn(&li)) return 1;
    return ((GetTickCount() - li.dwTime) < 120000u);
}

/* 系统已空闲多少秒: 打盹用. 拿不到就返回 0(当作一直在用) */
static double sys_idle_secs(void)
{
    static PFN_GLII pfn = NULL;
    LASTINPUTINFO li;

    if (!pfn) {
        pfn = (PFN_GLII)GetProcAddress(GetModuleHandleA("user32.dll"), "GetLastInputInfo");
        if (!pfn) return 0.0;
    }
    li.cbSize = sizeof(li);
    li.dwTime = 0;
    if (!pfn(&li)) return 0.0;
    return (double)(GetTickCount() - li.dwTime) / 1000.0;
}

static void dbg_log(const char *s)
{
    FILE *f;

    /* 正常使用不往盘上写日志: 否则点一次、滚一下都追加一行, 长期白占 IO 和空间 */
    if (!g_diagMode && !g_verbose) return;
    f = fopen("present.log", "a");
    if (!f) return;
    fprintf(f, "%s\n", s);
    fclose(f);
}

/* tcc 的头文件没带这条声明, 自己补, 免得隐式声明按 int 传参 */
int WINAPI WideCharToMultiByte(UINT cp, DWORD flags, const WCHAR *src, int cch,
                               char *dst, int cb, const char *defCh, int *used);
int WINAPI MultiByteToWideChar(UINT cp, DWORD flags, const char *src, int cch,
                               WCHAR *dst, int cchWide);
/* winmm 的定时器精度接口: tcc 的 windows.h 不带 mmsystem.h, 自己声明 */
int WINAPI timeBeginPeriod(UINT uPeriod);
int WINAPI timeEndPeriod(UINT uPeriod);
typedef void (CALLBACK *TIMEPROC)(UINT, UINT, DWORD_PTR, DWORD_PTR, DWORD_PTR);
UINT WINAPI timeSetEvent(UINT delay, UINT res, TIMEPROC cb, DWORD_PTR user, UINT flags);
BOOL WINAPI timeKillEvent(UINT id);
#define TSE_TIME_PERIODIC 1

static WCHAR *wide(const char *utf8)
{
    static WCHAR buf[320];
    int n;
    buf[0] = 0;
    n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, buf, 319);
    if (n <= 0) buf[0] = 0;
    return buf;
}

/* 第二块独立缓冲: 需要同时持有两段文案时用（如 MessageBoxW 的标题+正文） */
static WCHAR *wide2(const char *utf8)
{
    static WCHAR buf[320];
    int n;
    buf[0] = 0;
    n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, buf, 319);
    if (n <= 0) buf[0] = 0;
    return buf;
}

static float g_liftY = 0.0f;   /* 整体竖直位移(正=向上), 只在本帧绘制内有效 */

static float sy(float y, float s)
{
    return FOOT_Y - (FOOT_Y - y) * s - g_liftY;
}

/* 与 sy() 相同, 但不含整体竖直位移: 给"留在地面"的元素(悬浮光圈/投影)用 */
static float sy_base(float y, float s)
{
    return FOOT_Y - (FOOT_Y - y) * s;
}

static float sh(float v, float s)
{
    return v * s;
}

static void round_stroke(GpGraphics *g, GpPen *pen, float x, float y, float w, float h, float r)
{
    GpPath *p = NULL;
    if (r * 2.0f > w) r = w / 2.0f;
    if (r * 2.0f > h) r = h / 2.0f;
    GdipCreatePath(GP_FILL_MODE_WINDING, &p);
    GdipAddPathArc(p, x, y, r * 2.0f, r * 2.0f, 180.0f, 90.0f);
    GdipAddPathArc(p, x + w - r * 2.0f, y, r * 2.0f, r * 2.0f, 270.0f, 90.0f);
    GdipAddPathArc(p, x + w - r * 2.0f, y + h - r * 2.0f, r * 2.0f, r * 2.0f, 0.0f, 90.0f);
    GdipAddPathArc(p, x, y + h - r * 2.0f, r * 2.0f, r * 2.0f, 90.0f, 90.0f);
    GdipClosePathFigure(p);
    GdipDrawPath(g, pen, p);
    GdipDeletePath(p);
}

static void round_rect(GpGraphics *g, GpBrush *br, float x, float y, float w, float h, float r)
{
    GpPath *p = NULL;
    if (r * 2.0f > w) r = w / 2.0f;
    if (r * 2.0f > h) r = h / 2.0f;
    GdipCreatePath(GP_FILL_MODE_WINDING, &p);
    GdipAddPathArc(p, x, y, r * 2.0f, r * 2.0f, 180.0f, 90.0f);
    GdipAddPathArc(p, x + w - r * 2.0f, y, r * 2.0f, r * 2.0f, 270.0f, 90.0f);
    GdipAddPathArc(p, x + w - r * 2.0f, y + h - r * 2.0f, r * 2.0f, r * 2.0f, 0.0f, 90.0f);
    GdipAddPathArc(p, x, y + h - r * 2.0f, r * 2.0f, r * 2.0f, 90.0f, 90.0f);
    GdipClosePathFigure(p);
    GdipFillPath(g, br, p);
    GdipDeletePath(p);
}

static void arc_stroke(GpGraphics *g, GpPen *pen, float x, float y, float w, float h)
{
    GpPath *p = NULL;
    GdipCreatePath(GP_FILL_MODE_WINDING, &p);
    GdipAddPathArc(p, x, y, w, h, 180.0f, 180.0f);
    GdipDrawPath(g, pen, p);
    GdipDeletePath(p);
}

static void line_stroke(GpGraphics *g, GpPen *pen, float x1, float y1, float x2, float y2)
{
    GpPath *p = NULL;
    GdipCreatePath(GP_FILL_MODE_WINDING, &p);
    GdipAddPathLine(p, x1, y1, x2, y2);
    GdipDrawPath(g, pen, p);
    GdipDeletePath(p);
}

static void surface_free(Surface *s);   /* 前置声明: surface_create 失败路径要用它清理半成品 */

static int surface_create(Surface *s, int w, int h)
{
    BITMAPINFO bmi;

    memset(s, 0, sizeof(*s));
    s->w = w;
    s->h = h;
    s->stride = w * 4;
    if (GdipCreateBitmapFromScan0(w, h, 0, GP_PIXELFORMAT_32BPP_ARGB, NULL, &s->bmp) != GP_OK) return 0;
    if (GdipGetImageGraphicsContext(s->bmp, &s->g) != GP_OK) {
        GdipDisposeImage((GpImage *)s->bmp); s->bmp = NULL;
        return 0;
    }
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;   /* 负高度 = 自上而下, 与 GDI+ 行序一致 */
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    s->dib = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, (void **)&s->bits, NULL, 0);
    if (!s->dib) {
        surface_free(s);            /* 释放已建好的 g/bmp, 不留半成品 */
        return 0;
    }
    s->dc = CreateCompatibleDC(NULL);
    if (!s->dc) {
        surface_free(s);
        return 0;
    }
    SelectObject(s->dc, s->dib);
    return 1;
}

static void surface_free(Surface *s)
{
    if (s->g) { GdipDeleteGraphics(s->g); s->g = NULL; }
    if (s->bmp) { GdipDisposeImage((GpImage *)s->bmp); s->bmp = NULL; }
    if (s->dc) { DeleteDC(s->dc); s->dc = NULL; }
    if (s->dib) { DeleteObject(s->dib); s->dib = NULL; }
    s->bits = NULL;
}

/* UI 层字号固定: 14 号基准 + DPI, 不随角色缩放变化 */
static void rebuild_font_scale(void)
{
    if (g_fontUi) {
        GdipDeleteFont(g_fontUi);
        g_fontUi = NULL;
    }
    if (!g_family) return;
    GdipCreateFont(g_family, 14.0f * g_uiScale, GP_FONT_STYLE_REGULAR, GP_UNIT_PIXEL, &g_fontUi);
}

/* 在「已按 scale 缩放」的坐标系里画字: 字号是物理像素, 不受 world transform 影响;
   画完把坐标系恢复成同一个 scale, 避免把调用方的变换改坏 */
static void text_at(GpGraphics *g, const WCHAR *w, int len, float lx, float ly, float lw, float lh, float scale)
{
    GpRectF box;

    if (!g_fontUi || len <= 0) return;
    GdipResetWorldTransform(g);
    box.X = lx * scale;
    box.Y = ly * scale;
    box.Width = lw * scale;
    box.Height = lh * scale;
    GdipDrawString(g, w, len, g_fontUi, &box, NULL, bText);
    GdipScaleWorldTransform(g, scale, scale, GP_MATRIX_APPEND);
}

/* 直接按物理像素画字(气泡窗口自身就是物理尺寸, 没有变换) */
static void text_phys(GpGraphics *g, const WCHAR *w, int len, float x, float y, float ww, float hh)
{
    GpRectF box;

    if (!g_fontUi || len <= 0) return;
    box.X = x;
    box.Y = y;
    box.Width = ww;
    box.Height = hh;
    GdipDrawString(g, w, len, g_fontUi, &box, NULL, bText);
}

/* 量一段文字的物理宽度, 用来把气泡撑到正好装下 */

/* 显示缩放 = 屏幕 DPI 比例 * 用户滚轮微调 */
static void compute_scale(void)
{
    HDC dc;
    int dpi;

    dc = GetDC(NULL);
    dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(NULL, dc);
    if (dpi < 96) dpi = 96;
    if (dpi > 288) dpi = 288;
    g_dpiScale = (float)dpi / 96.0f;
    if (g_userScale < 0.25f) g_userScale = 0.25f;
    if (g_userScale > 2.2f) g_userScale = 2.2f;
    g_scale = g_dpiScale * g_userScale;
    if (g_scale < 0.3f) g_scale = 0.3f;
    if (g_scale > 3.6f) g_scale = 3.6f;
    g_menuScale = g_dpiScale;
    if (g_menuScale < 1.0f) g_menuScale = 1.0f;
    g_uiScale = g_menuScale;    /* UI 层跟 DPI, 不跟角色缩放 */
    g_winW = (int)(PET_W * g_scale + 0.5f);
    g_winH = (int)(PET_H * g_scale + 0.5f);
    if (g_winW < 60) g_winW = 60;
    if (g_winH < 70) g_winH = 70;
    rebuild_font_scale();
}

static int init_gfx(void)
{
    GdiplusStartupInput in;

    memset(&in, 0, sizeof(in));
    in.GdiplusVersion = 1;
    g_ulp = (PFN_ULW)GetProcAddress(GetModuleHandleA("user32.dll"), "UpdateLayeredWindow");
    g_ulwi = (PFN_ULWI)GetProcAddress(GetModuleHandleA("user32.dll"), "UpdateLayeredWindowIndirect");
    if (GdiplusStartup(&g_token, &in, NULL) != GP_OK) return 0;

    GdipCreateSolidFill(C_WHITE, &bWhite);
    GdipCreateSolidFill(C_VISOR, &bVisor);
    GdipCreateSolidFill(C_SHOULDER, &bShoulder);
    GdipCreateSolidFill(C_EYE, &bEye);
    GdipCreateSolidFill(C_BUBBLE, &bBubble);
    GdipCreateSolidFill(C_TEXT, &bText);
    GdipCreateSolidFill(C_CORE_GLOW, &bGlow);
    GdipCreateSolidFill(0x26000000u, &bGround);
    GdipCreateSolidFill(0xFFFFFFFFu, &bHi);
    GdipCreateSolidFill(0x14FFFFFFu, &bHiSoft);
    GdipCreateSolidFill(0xFF12131Au, &bInk);
    GdipCreateSolidFill(0xFF12131Au, &bLine);
    GdipCreateSolidFill(0xFFFFFFFFu, &bHand);
    GdipCreateSolidFill(0x44000000u, &bRing);
    GdipCreateSolidFill(0xFFF59E42u, &bAntBall);

    GdipCreatePen1(C_ANT, 3.6f, GP_UNIT_PIXEL, &penAnt);
    GdipCreateSolidFill(0xF7FFFFFF, &bMenuBg);
    GdipCreateSolidFill(0xFFEAF4FF, &bMenuHi);
    GdipCreatePen1(0xFFCFE2FF, 1.0f, GP_UNIT_PIXEL, &penMenuEdge);
    GdipCreatePen1(0xFFE3EEFF, 1.0f, GP_UNIT_PIXEL, &penMenuLine);
    GdipCreatePen1(C_ANT, 2.2f, GP_UNIT_PIXEL, &penCheck);
    GdipCreateSolidFill(0xF7FFFFFFu, &bToastCard);
    GdipCreateSolidFill(0xFFFFB44Au, &bToastAccent);   /* 暖琥珀: 提醒的意思, 不用天线的蓝 */
    GdipCreatePen1(0xFFD8E4F5u, 1.0f, GP_UNIT_PIXEL, &penToastEdge);
    GdipCreatePen1(0xFF8A97A8u, 1.8f, GP_UNIT_PIXEL, &penToastX);
    GdipCreatePen1(0xFFFFB642, 3.0f, GP_UNIT_PIXEL, &penBolt);   /* 琥珀色闪电 */

    if (GdipCreateFontFamilyFromName(L"Microsoft YaHei", NULL, &g_family) != GP_OK) {
        GdipCreateFontFamilyFromName(L"Arial", NULL, &g_family);
    }
    GdipCreateFont(g_family, 12.0f, GP_FONT_STYLE_REGULAR, GP_UNIT_PIXEL, &g_font);
    return 1;
}

/* RGB 按 k100/100 由 a 混向 b (alpha 固定 0xFF) */
static unsigned mix_rgb(unsigned a, unsigned b, int k100)
{
    int ar = (int)((a >> 16) & 0xFFu), ag = (int)((a >> 8) & 0xFFu), ab = (int)(a & 0xFFu);
    int br = (int)((b >> 16) & 0xFFu), bg = (int)((b >> 8) & 0xFFu), bb = (int)(b & 0xFFu);
    int r = ar + (br - ar) * k100 / 100;
    int g = ag + (bg - ag) * k100 / 100;
    int bl = ab + (bb - ab) * k100 / 100;
    if (r < 0) r = 0; if (r > 255) r = 255;
    if (g < 0) g = 0; if (g > 255) g = 255;
    if (bl < 0) bl = 0; if (bl > 255) bl = 255;
    return 0xFF000000u | ((unsigned)r << 16) | ((unsigned)g << 8) | (unsigned)bl;
}

static void apply_skin(void)
{
    const Skin *s = &SKINS[g_skin];
    GdipSetSolidFillColor(bWhite, s->body);
    GdipSetSolidFillColor(bVisor, s->visor);
    GdipSetSolidFillColor(bEye, s->eye);
    GdipSetSolidFillColor(bShoulder, s->shoulder);
    GdipSetSolidFillColor(bAntBall, s->ant);
    /* 没有深色粗描边, 走 icon 那种"软边": 壳体 / 手 / 耳片用同一层边, 缩到 25% 也认得清 */
    GdipSetSolidFillColor(bLine, s->outline);
    /* 手 = "壳色"掺 "手色" => 一副与壳体呼应的浅色手套 */
    GdipSetSolidFillColor(bHand, mix_rgb(s->body, s->limb, 40));
    GdipSetPenColor(penAnt, s->ant);
}

/* 浮空机风(按 icon-preview): 白壳圆角方 + 深蓝屏幕 + 蓝眼 + 橙天线 + 两只小圆球手 + 底部悬浮光圈.
   没有脚 —— 一直处于浮空状态, 情绪全部靠姿态偏移表达(上下浮动 / 抬手 / 压扁回弹 / 眯眼),
   以后要加动作也只需驱动既有参数, 不用再补关节.
   注意: GDI+ 的 float 实参一律先落局部变量再传, 直传表达式会踩 tcc x64 的寄存器缺陷. */
static void draw_pet_float(GpGraphics *g, float sY, float sway, float armOut,
                           float armBobL, float armBobR, float squint, float glow,
                           float headDx, int rotorOn, float rotorPhase, int boltOn)
{
    const Skin *sk = &SKINS[g_skin];
    float syv = sY;
    float glowv = glow;
    float cx = 120.0f + sway + headDx;

    float shellW;
    float shellH;
    float shellTop;
    float shellL;
    float shellR;
    float shellBot;
    float r;
    float rim;

    float earW;
    float earH;
    float earY;
    float earLx;
    float earRx;

    float visorW;
    float visorH;
    float visorX;
    float visorY;
    float visorR;

    float eyeD;
    float eyeD0;
    float eyeH;
    float eyeTop;
    float eyeLx;
    float eyeRx;
    float glintW;
    float glintH;
    float glintLx;
    float glintRx;
    float glintY;

    float handD;
    float handLx;
    float handRx;
    float handY;
    float handLY;
    float handRY;
    float handHalf;

    float antBaseY;
    float antTipY;
    float antBallD;
    float antBallLx;
    float antBallY;

    float ringW;
    float ringH;
    float ringX;
    float ringY;
    float coreW;
    float coreH;
    float coreX;
    float coreY;
    float thrW;
    float thrH;
    float thrY;
    float thrLx;
    float thrRx;

    float rotorY;
    float rotorW2;
    float rotorX;
    float boltX;
    float boltY;

    int front = ((float)fabs(g_turn) < 0.52f);

    shellW = 172.0f;
    shellH = sh(140.0f, syv);
    shellTop = sy(56.0f, syv);
    shellL = cx - shellW * 0.5f;
    shellR = shellL + shellW;
    shellBot = shellTop + shellH;
    r = 44.0f;
    rim = 4.0f;

    earW = 22.0f;
    earH = sh(34.0f, syv);
    earY = sy(108.0f, syv);
    earLx = shellL - 16.0f;
    earRx = shellR - 6.0f;

    visorW = 132.0f;
    visorH = sh(62.0f, syv);
    visorX = cx - visorW * 0.5f;
    visorY = sy(96.0f, syv);
    visorR = 26.0f;

    eyeD0 = sh(34.0f, syv);
    eyeH = eyeD0 * (1.0f - 0.84f * squint);
    if (eyeH < 2.0f) eyeH = 2.0f;
    eyeD = 34.0f;
    eyeTop = visorY + (visorH - eyeD0) * 0.5f + (eyeD0 - eyeH) * 0.5f + g_eyeDy;
    eyeLx = cx - 47.0f + g_eyeDx;
    eyeRx = cx + 13.0f + g_eyeDx;
    glintW = 9.0f;
    glintH = sh(9.0f, syv);
    glintLx = eyeLx + 6.0f;
    glintRx = eyeRx + 6.0f;
    glintY = eyeTop + sh(7.0f, syv);

    handD = 34.0f;
    handHalf = handD * 0.5f;
    handLx = cx - shellW * 0.5f - handD * 0.62f - armOut;
    handRx = cx + shellW * 0.5f - handD * 0.38f + armOut;
    handY = sy(148.0f, syv);
    handLY = handY + armBobL;
    handRY = handY + armBobR;

    antBaseY = shellTop + sh(4.0f, syv);
    antTipY = sy(40.0f, syv);
    antBallD = 18.0f;
    antBallLx = cx - 9.0f;
    antBallY = antTipY - 16.0f;

    ringW = 158.0f;
    ringH = sh(28.0f, syv);
    ringX = cx - ringW * 0.5f;
    ringY = sy(206.0f, syv);
    coreW = 104.0f;
    coreH = sh(13.0f, syv);
    coreX = cx - coreW * 0.5f;
    coreY = sy(214.0f, syv);
    thrW = 20.0f;
    thrH = sh(9.0f, syv);
    thrY = sy(204.0f, syv);
    thrLx = cx - 40.0f;
    thrRx = cx + 20.0f;

    rotorY = shellTop - sh(16.0f, syv);
    rotorW2 = 10.0f + 34.0f * (float)fabs(cos(rotorPhase));
    rotorX = cx - rotorW2 * 0.5f;

    boltX = cx - 5.0f;
    boltY = shellBot - sh(46.0f, syv);

    /* ---- 底部悬浮光圈(先画, 在身体后面): 一叠同心椭圆, 由虚到实 ---- */
    {
        float gx;
        float gy;
        float gw;
        float gh;
        float rx;
        float ry;
        float rw;
        float rh;
        float kx;
        float ky;
        float kw;
        float kh;

        /* 光圈固定在地面高度: 弹跳时抬的是身体, 光圈留在原处, 才有"腾空"的感觉 */
        gw = ringW + 26.0f;
        gh = ringH + 16.0f;
        gx = cx - gw * 0.5f;
        gy = sy_base(198.0f, syv);

        rw = ringW;
        rh = ringH;
        rx = cx - rw * 0.5f;
        ry = sy_base(206.0f, syv);

        kw = 92.0f;
        kh = sh(12.0f, syv);
        kx = cx - kw * 0.5f;
        ky = sy_base(215.0f, syv);

        GdipSetSolidFillColor(bRing, 0x30000000u | (sk->core & 0x00FFFFFFu));
        GdipFillEllipse(g, bRing, gx, gy, gw, gh);
        GdipSetSolidFillColor(bRing, 0x7A000000u | (mix_rgb(sk->core, 0xFFFFFFFFu, 25) & 0x00FFFFFFu));
        GdipFillEllipse(g, bRing, rx, ry, rw, rh);
        GdipSetSolidFillColor(bRing, 0xE6000000u | (mix_rgb(sk->core, 0xFFFFFFFFu, 60) & 0x00FFFFFFu));
        GdipFillEllipse(g, bRing, kx, ky, kw, kh);
    }

    /* ---- 耳朵片(圆角小凸起, 先画被壳体压住一半) ---- */
    round_rect(g, bShoulder, earLx, earY, earW, earH, 10.0f);
    round_rect(g, bShoulder, earRx, earY, earW, earH, 10.0f);

    /* ---- 天线(根部被壳体盖住) ---- */
    line_stroke(g, penAnt, cx, antBaseY, cx, antTipY);
    GdipFillEllipse(g, bAntBall, antBallLx, antBallY, antBallD, antBallD);

    /* ---- 壳体: 软边 + 白壳 ---- */
    {
        float ow;
        float oh;
        float ox;
        float oy;
        float orr;

        ow = shellW + rim * 2.0f;
        oh = shellH + rim * 2.0f;
        ox = shellL - rim;
        oy = shellTop - rim;
        orr = r + rim;
        round_rect(g, bLine, ox, oy, ow, oh, orr);
    }
    round_rect(g, bWhite, shellL, shellTop, shellW, shellH, r);

    if (front) {
        /* ---- 屏幕脸: 深蓝圆角屏 + 蓝眼 ---- */
        round_rect(g, bVisor, visorX, visorY, visorW, visorH, visorR);
        if (g_symOn) {
            float scx = cx;
            float scy = visorY + visorH * 0.5f;
            float sw = 8.0f;
            float sx = scx - sw * 0.5f;

            if (g_symKind == SYM_EXCL) {
                /* 感叹号: 一条竖 + 一个点, 都用圆头椭圆 */
                float by = sh(20.0f, syv);
                float y0 = scy - by;
                float y1 = scy + by * 0.3f;
                float y2 = scy + by * 0.68f;
                float y3 = scy + by;
                GdipFillEllipse(g, bEye, sx, y0, sw, y1 - y0);
                GdipFillEllipse(g, bEye, sx, y2, sw, y3 - y2);
            } else {
                /* z: 上横 / 斜 / 下横 */
                float zw = 30.0f;
                float zh = sh(22.0f, syv);
                float zx = scx - zw * 0.5f;
                float zy = scy - zh * 0.5f;
                float zx2 = zx + zw;
                float zyb = zy + zh;
                line_stroke(g, penAnt, zx, zy, zx2, zy);
                line_stroke(g, penAnt, zx2, zy, zx, zyb);
                line_stroke(g, penAnt, zx, zyb, zx2, zyb);
            }
        } else if (squint > 0.92f) {
            /* 眯到极窄时画一条亮线, 比压扁的椭圆干净 */
            float lh = eyeH * 0.30f;
            float ly = eyeTop + eyeH * 0.35f;
            GdipFillEllipse(g, bEye, eyeLx, ly, eyeD, lh);
            GdipFillEllipse(g, bEye, eyeRx, ly, eyeD, lh);
        } else {
            GdipFillEllipse(g, bEye, eyeLx, eyeTop, eyeD, eyeH);
            GdipFillEllipse(g, bEye, eyeRx, eyeTop, eyeD, eyeH);
            if (glowv > 0.2f) {
                GdipFillEllipse(g, bHi, glintLx, glintY, glintW, glintH);
                GdipFillEllipse(g, bHi, glintRx, glintY, glintW, glintH);
            }
        }
    } else {
        /* 背面: 一块浅蓝背板 + 小圆点 */
        {
            float bpX = cx - 44.0f;
            float bpY = sy(104.0f, syv);
            float bpW = 88.0f;
            float bpH = sh(54.0f, syv);
            float dpX = cx - 6.0f;
            float dpY = sy(126.0f, syv);
            float dpD = 12.0f;
            round_rect(g, bShoulder, bpX, bpY, bpW, bpH, 16.0f);
            GdipFillEllipse(g, bEye, dpX, dpY, dpD, sh(dpD, syv));
        }
    }

    /* ---- 两只小圆球手(后画, 在前) ---- */
    {
        float hr = handD + rim * 2.0f;
        float hlx = handLx - rim;
        float hly = handLY - rim;
        float hrx = handRx - rim;
        float hry = handRY - rim;
        GdipFillEllipse(g, bLine, hlx, hly, hr, hr);
        GdipFillEllipse(g, bLine, hrx, hry, hr, hr);
        GdipFillEllipse(g, bHand, handLx, handLY, handD, handD);
        GdipFillEllipse(g, bHand, handRx, handRY, handD, handD);
    }

    /* ---- 充电闪电 ---- */
    if (boltOn) {
        float x0 = boltX + 9.0f;
        float x1 = boltX + 1.0f;
        float x2 = boltX + 7.0f;
        float x3 = boltX - 1.0f;
        float y0 = boltY;
        float y1 = boltY + 12.0f;
        float y2 = boltY + 24.0f;
        line_stroke(g, penBolt, x0, y0, x1, y1);
        line_stroke(g, penBolt, x1, y1, x2, y1);
        line_stroke(g, penBolt, x2, y1, x3, y2);
    }

    /* ---- 竹蜻蜓 ---- */
    if (rotorOn) {
        float topY = rotorY;
        float headY = rotorY - sh(10.0f, syv);
        float barY = rotorY - sh(14.0f, syv);
        float barH = sh(7.0f, syv);
        line_stroke(g, penAnt, cx, topY, cx, headY);
        GdipFillEllipse(g, bAntBall, rotorX, barY, rotorW2, barH);
    }
}

/* 统一入口: 造型只有浮空机一种, 这里只负责套上皮肤配色并转发.
   保留独立函数是为了让 render_scene / 自检 / 截图脚本的调用点不用改. */
static void draw_pet(GpGraphics *g, float sY, float sway, float armOut, float armBobL, float armBobR,
                     float squint, float glow, float headDx,
                     int rotorOn, float rotorPhase, int boltOn, float liftY)
{
    apply_skin();
    g_liftY = liftY;
    draw_pet_float(g, sY, sway, armOut, armBobL, armBobR, squint, glow, headDx,
                   rotorOn, rotorPhase, boltOn);
    g_liftY = 0.0f;
}

static void surface_lock(Surface *s)
{
    GpRect rect;
    GpBitmapData data;
    int y;
    int x;
    int a;
    BYTE *src;
    BYTE *dst;

    rect.X = 0;
    rect.Y = 0;
    rect.Width = s->w;
    rect.Height = s->h;
    memset(&data, 0, sizeof(data));
    if (GdipBitmapLockBits(s->bmp, &rect, GP_IMAGE_LOCK_READ, GP_PIXELFORMAT_32BPP_ARGB, &data) != GP_OK) return;

    for (y = 0; y < s->h; y++) {
        src = (BYTE *)data.Scan0 + (long)y * data.Stride;
        dst = s->bits + (long)y * s->stride;
        for (x = 0; x < s->w; x++) {
            a = src[3];
            if (a == 0) {
                dst[0] = 0; dst[1] = 0; dst[2] = 0; dst[3] = 0;
            } else if (a == 255) {
                dst[0] = src[0]; dst[1] = src[1]; dst[2] = src[2]; dst[3] = 255;
            } else {
                dst[0] = (BYTE)((src[0] * a + 127) / 255);
                dst[1] = (BYTE)((src[1] * a + 127) / 255);
                dst[2] = (BYTE)((src[2] * a + 127) / 255);
                dst[3] = (BYTE)a;
            }
            src += 4;
            dst += 4;
        }
    }
    GdipBitmapUnlockBits(s->bmp, &data);
}

/* ---- 局部上屏(A): 全身几何一动不动的时候, 屏幕上只有眼窝在变
   (眨眼 / 眼神跟随 / 打盹闭眼), 这时只提交那一块 DIB, 不走整窗 2.2MB ---- */
static int g_partialOn = 0;
static RECT g_partialR;

static void render_scene(double t)
{
    float sY = 1.0f;
    float sway = 0.0f;
    float armOut = 0.0f;
    float armBobL = 0.0f;
    float armBobR = 0.0f;
    float squint = 0.0f;
    float glow = 1.0f;
    float headDx = 0.0f;
    int rotorOn = 0;
    float rotorPhase = 0.0f;
    int boltOn = 0;
    double phase;
    float a;
    float lift;
    float liftY = 0.0f;   /* 整体竖直偏移, 浮空/弹跳用 */
    float ringFlash = 0.0f;

    if (!g_idle) sY += 0.028f * (float)sin(t * 2.0 * 3.14159 / 3.4);

    /* 空闲微动画: 1.5s 一段, 两手反相摆动 + 轻微起伏, 结束后回到静止姿势 */
    if (g_microOn) {
        phase = (t - g_microStart) / 1.5;
        if (phase >= 1.0) {
            g_microOn = 0;
        } else {
            float mb = (float)sin(phase * 3.14159);
            armBobL = 5.5f * mb * (float)sin(phase * 3.14159 * 4.0);
            armBobR = -5.5f * mb * (float)sin(phase * 3.14159 * 4.0);
            armOut = 1.6f * mb;
            /* 浮空机: 不压身体, 改成整体缓慢上下浮动 + 光圈随之一明一暗 */
            liftY += 4.5f * mb * (float)fabs(sin(phase * 3.14159 * 2.0));
            ringFlash = 0.35f * mb;
        }
    }

    /* 动作期: 两手反相轻摆 + 极慢的横向开合; 25% 缩放下 1 画布像素 ≈ 0.3 屏幕像素,
       所以幅度按画布给到 5px(≈1.5 屏幕像素)才看得见在动 */
    if (!g_idle) {
        armBobL = 5.0f * (float)sin(t * 2.0 * 3.14159 / 2.6);
        armBobL += 1.4f * (float)sin(t * 2.0 * 3.14159 / 1.05);
        armBobR = 5.0f * (float)sin(t * 2.0 * 3.14159 / 2.6 + 3.14159f);
        armBobR += 1.4f * (float)sin(t * 2.0 * 3.14159 / 1.05 + 3.14159f);
        armOut = 2.2f * (float)sin(t * 2.0 * 3.14159 / 5.3);
    }

    if (!g_blinkOn && t >= g_nextBlink) {
        g_blinkOn = 1;
        g_blinkStart = t;
    }
    if (g_blinkOn) {
        phase = (t - g_blinkStart) / 0.16;
        if (phase >= 1.0) {
            g_blinkOn = 0;
            phase = 1.0;
            g_nextBlink = t + 2.4 + (double)(rand() % 300) / 100.0;
        }
        squint = (float)(phase < 0.5 ? phase * 2.0 : (1.0 - phase) * 2.0);
        if (squint > 1.0f) squint = 1.0f;
        if (squint < 0.0f) squint = 0.0f;
    }

    if (g_pressOn) {
        phase = (t - g_pressStart) / 0.34;
        if (phase >= 1.0) {
            g_pressOn = 0;
        } else {
            float pb = (float)sin(phase * 3.14159);
            sY -= 0.10f * pb;
            if (phase > 0.6) sY += 0.035f * (float)sin((phase - 0.6) / 0.4 * 3.14159);  /* 回弹过冲 */
            armOut += 8.0f * pb;
            liftY += 3.0f * pb;
            ringFlash += 0.5f * pb;
            armBobL -= 5.0f * (float)sin(phase * 3.14159);
            armBobR -= 5.0f * (float)sin(phase * 3.14159);
        }
    }

    if (g_animKind) {
        phase = (t - g_animStart) / 1.6;
        if (phase >= 1.0) {
            g_animKind = 0;
        } else {
            a = (float)sin(phase * 3.14159);
            if (g_animKind == 1) {
                glow += 0.9f * a;
                sY -= 0.02f * a;
                if (squint < 0.3f) squint = 0.22f * a;
            } else if (g_animKind == 2) {
                sway = 3.2f * (float)sin(phase * 3.14159 * 4.0);
                squint += 0.22f * a;
                if (squint > 1.0f) squint = 1.0f;
            } else if (g_animKind == 3) {
                armOut = 9.0f * a;
                sY += 0.008f * a;
            } else if (g_animKind == 4) {
                headDx = 10.0f * (float)sin(phase * 3.14159 * 2.0);
                glow += 0.45f * a;
            } else if (g_animKind == 6) {
                /* 打哈欠/伸懒腰: 抬手 -> 举着眯眼 -> 放下 */
                if (phase < 0.28) lift = (float)phase / 0.28f;
                else if (phase < 0.72) lift = 1.0f;
                else lift = (float)(1.0 - phase) / 0.28f;
                if (lift < 0.0f) lift = 0.0f;
                if (lift > 1.0f) lift = 1.0f;
                armBobL -= 30.0f * lift;
                armBobR -= 30.0f * lift;
                armOut += 5.0f * lift;
                sY += 0.020f * lift;
                if (squint < 0.88f * lift) squint = 0.88f * lift;
                armBobL += 1.3f * lift * (float)sin(phase * 3.14159 * 6.0);
                armBobR -= 1.3f * lift * (float)sin(phase * 3.14159 * 6.0);
            } else if (g_animKind == 5) {
                /* 抬手打招呼: 右手举起来挥两下 */
                armBobR -= 20.0f * a;
                armBobR -= 6.0f * a * (float)sin(phase * 3.14159 * 4.0);
                armBobL += 3.0f * a;
                armOut += 6.0f * a;
                if (squint < 0.18f) squint = 0.18f * a;
                sY -= 0.008f * a;
            } else if (g_animKind == 7) {
                /* 提醒: 弹跳两下 + 光圈闪一下(比挥手更有提醒感, 又不吵) */
                float ifb = (float)fabs(sin(phase * 3.14159 * 2.0));
                liftY += 12.0f * ifb;
                ringFlash += 0.85f * ifb;
                armBobL -= 7.0f * ifb;
                armBobR -= 7.0f * ifb;
                armOut += 4.0f * ifb;
                if (squint < 0.12f) squint = 0.12f * ifb;
            } else if (g_animKind == 8) {
                /* 思考: 眼睛缩成小点 + 身体微偏 + 慢慢左右摆动 */
                if (squint < 0.52f) squint = 0.52f * a;
                headDx += 6.0f * a;
                sway += 2.2f * a * (float)sin(phase * 3.14159 * 3.0);
                armBobL -= 3.0f * a;
                armBobR -= 1.0f * a;
            }
        }
    }

    /* 自主行为动画覆盖 */
    rotorOn = 0;
    rotorPhase = 0.0f;
    boltOn = 0;
    if (g_behKind == BEH_COPTER) {
        double pd = t - g_behStart;
        rotorOn = 1;
        rotorPhase = (float)(t * 22.0);
        sY -= 0.05f;
        sY -= 0.02f * (float)sin(pd * 6.0);          /* 悬停轻晃 */
        sway += 1.5f * (float)sin(pd * 3.0);
        armOut += 3.0f + 1.2f * (float)sin(pd * 6.0);
        armBobL = 1.8f * (float)sin(pd * 5.0);
        armBobR = 1.8f * (float)sin(pd * 5.0 + 3.14159f);
    } else if (g_behKind == BEH_CLIMB) {
        armOut = -7.0f * (float)sin((t - g_behStart) * 9.0);   /* 双臂交替扒墙 */
        armBobL = 4.5f * (float)sin((t - g_behStart) * 9.0);
        armBobR = -4.5f * (float)sin((t - g_behStart) * 9.0);
        sY -= 0.012f * (float)sin((t - g_behStart) * 18.0);
    } else if (g_behKind == BEH_WALKOUT || g_behKind == BEH_WALKBACK) {
        sY -= 0.035f * (float)fabs(sin(t * 10.0));   /* 走路颠簸 */
        armBobL = 4.0f * (float)sin(t * 10.0);        /* 双手交替摆臂 */
        armBobR = -4.0f * (float)sin(t * 10.0);
        headDx += 2.0f * (float)sin(t * 10.0);       /* 身体小摆动 */
    } else if (g_behKind == BEH_CHARGE) {
        glow = 0.55f + 0.45f * (float)fabs(sin(t * 4.0));
        squint = 1.0f;                               /* 充电时眯眼享受 */
        boltOn = 1;
    }

    /* ---- 眼神跟随: 瞳孔朝鼠标方向偏一点, 最便宜的"它看着我"反馈 ---- */
    if (!g_diagMode) {
        POINT mp;
        float tx;
        float ty;
        float len;
        float ease;

        GetCursorPos(&mp);
        tx = (float)mp.x - ((float)g_winX + g_winW * 0.5f);
        ty = (float)mp.y - ((float)g_winY + g_winH * 0.42f);
        len = (float)sqrt(tx * tx + ty * ty);
        if (len > 8.0f) {
            tx = tx / len * 6.0f;      /* 最多偏 6 画布像素(25% 缩放下约 1.5 屏幕像素) */
            ty = ty / len * 3.2f;
        } else {
            tx = 0.0f;
            ty = 0.0f;
        }
        ease = g_idle ? 0.06f : 0.16f;
        g_eyeDx += (tx - g_eyeDx) * ease;
        g_eyeDy += (ty - g_eyeDy) * ease;
    }

    /* ---- 打盹: 系统空闲满 3 分钟 -> 闭眼成一线 + 光圈变暗; 一动鼠标自己醒 ---- */
    {
        double idleSec;
        float dozeTo;
        float dozeEase;

        idleSec = g_diagMode ? 0.0 : sys_idle_secs();
        dozeTo = (idleSec > 180.0 && !g_animKind && !g_microOn && !g_behKind) ? 1.0f : 0.0f;
        dozeEase = 0.10f;
        g_doze += (dozeTo - g_doze) * dozeEase;
        if (g_doze > 0.02f) {
            if (squint < g_doze) squint = g_doze;   /* squint 到 1 时绘制端画一条亮线 = 闭眼 */
            glow *= (1.0f - 0.55f * g_doze);
        }
    }

    /* ---- 屏幕符号: 提醒 -> !, 打盹 -> z; 事件结束后再放 2.4 秒才消退 ---- */
    {
        int wantSym = SYM_NONE;

        if (g_doze > 0.72f) wantSym = SYM_Z;
        else if (g_animKind == 7) wantSym = SYM_EXCL;

        if (wantSym != SYM_NONE) {
            if (g_symKind != wantSym) {
                g_symKind = wantSym;
                g_symStart = t;
            }
            g_symOn = 1;
        } else if (g_symKind != SYM_NONE && (t - g_symStart) < 2.4) {
            g_symOn = 1;
        } else {
            g_symKind = SYM_NONE;
            g_symOn = 0;
        }
    }

    GdipResetWorldTransform(g_pet.g);
    GdipSetCompositingMode(g_pet.g, GP_COMPOSITING_SOURCE_COPY);
    GdipGraphicsClear(g_pet.g, 0x00000000);
    GdipSetCompositingMode(g_pet.g, 0);
    GdipSetSmoothingMode(g_pet.g, GP_SMOOTHING_ANTIALIAS);
    GdipSetPixelOffsetMode(g_pet.g, GP_PIXEL_OFFSET_HIGH_QUALITY);
    GdipScaleWorldTransform(g_pet.g, g_scale, g_scale, GP_MATRIX_APPEND);

    /* 脏区判定: 只要有一项身体参数在动, 就是整窗; 全都静止才走局部.
       g_doze 会把 glow 拉暗(全身变), g_turn 会整只翻面, 都必须排除在外 */
    g_partialOn = 0;
    if (!g_behKind && !g_animKind && !g_microOn && !g_pressOn && !g_symOn &&
        rotorOn == 0 && boltOn == 0 && g_doze < 0.02f &&
        fabs((double)g_turn) < 0.001 &&
        fabs((double)(sY - 1.0f)) < 0.0006 && fabs((double)sway) < 0.01 &&
        fabs((double)armOut) < 0.01 && fabs((double)armBobL) < 0.01 &&
        fabs((double)armBobR) < 0.01 && fabs((double)headDx) < 0.01 &&
        fabs((double)liftY) < 0.01 && fabs((double)ringFlash) < 0.001) {
        g_partialOn = 1;
        /* 画布坐标: 面板(54..186, 96..158) + 瞳孔横移 ±6 / 竖移 ±3.2 + 高光,
           四边各留 8px 余量, 免得眼部光晕在边缘留一条 */
        g_partialR.left = 46;
        g_partialR.top = 88;
        g_partialR.right = 194;
        g_partialR.bottom = 168;
    }

    draw_pet(g_pet.g, sY, sway, armOut, armBobL, armBobR, squint, glow + ringFlash, headDx,
             rotorOn, rotorPhase, boltOn, liftY);
    surface_lock(&g_pet);
}

static int g_ulwCount = 0;      /* 上屏次数: 切子列时应当只 +1, 多了就是有中间帧(闪) */

static int g_partialSkip = 0;

static void present_surface_a_rect(HWND hwnd, Surface *s, int x, int y, int alpha, RECT *prc);

static void present_surface_a(HWND hwnd, Surface *s, int x, int y, int alpha)
{
    present_surface_a_rect(hwnd, s, x, y, alpha, 0);
}

static void present_surface_a_rect(HWND hwnd, Surface *s, int x, int y, int alpha, RECT *prc)
{
    HDC screen;
    POINT dst;
    SIZE sz;
    POINT src;
    BLENDFUNCTION bf;

    if (!g_ulp || !s->dc) return;
    if (alpha < 0) alpha = 0;
    if (alpha > 255) alpha = 255;
    screen = GetDC(NULL);
    dst.x = x;
    dst.y = y;
    sz.cx = s->w;
    sz.cy = s->h;
    src.x = 0;
    src.y = 0;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = (BYTE)alpha;
    bf.AlphaFormat = AC_SRC_ALPHA;
    if (g_ulwi && prc) {
        ULWINFO ui;
        memset(&ui, 0, sizeof(ui));
        ui.cbSize = sizeof(ui);
        ui.hdcDst = screen;
        ui.pptDst = &dst;
        ui.psize = &sz;
        ui.hdcSrc = s->dc;
        ui.pptSrc = &src;
        ui.crKey = 0;
        ui.pblend = &bf;
        ui.dwFlags = ULW_ALPHA;
        ui.prcDirty = prc;
        g_ulwi(hwnd, &ui);
    } else {
        g_ulp(hwnd, screen, &dst, &sz, s->dc, &src, 0, &bf, ULW_ALPHA);
    }
    g_ulwCount++;
    ReleaseDC(NULL, screen);
}

static void present_surface(HWND hwnd, Surface *s, int x, int y)
{
    present_surface_a(hwnd, s, x, y, 255);
}

static void present(void)
{
    if (!g_hwnd || !g_pet.dc) return;
    present_surface(g_hwnd, &g_pet, g_winX, g_winY);
}

/* 每帧上屏: 局部状态只提交眼窝, 其它一律整窗.
   另外每 45 帧(约 1.8s)整窗校正一次 —— 脏区万一算漏, 最多两秒就被抹平 */
static void present_tick(void)
{
    RECT r;
    int x;
    int y;
    int w;
    int h;

    if (!g_hwnd || !g_pet.dc) return;
    if (!g_partialOn || g_partialSkip >= 45) {
        g_partialSkip = 0;
        present();
        return;
    }
    g_partialSkip++;
    x = (int)(g_partialR.left * g_scale);
    y = (int)(g_partialR.top * g_scale);
    w = (int)((g_partialR.right - g_partialR.left) * g_scale);
    h = (int)((g_partialR.bottom - g_partialR.top) * g_scale);
    if (w < 8) w = 8;
    if (h < 8) h = 8;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x + w > g_pet.w) w = g_pet.w - x;
    if (y + h > g_pet.h) h = g_pet.h - y;
    r.left = g_winX + x;
    r.top = g_winY + y;
    r.right = r.left + w;
    r.bottom = r.top + h;
    present_surface_a_rect(g_hwnd, &g_pet, g_winX, g_winY, 255, &r);
}

/* ---------------- 气泡: 独立窗口, 固定 14 号字, 不跟角色缩放 ---------------- */

static void sync_timer(void);

static Surface g_bub;
static HWND g_bubWnd = NULL;
static int g_bubClassReady = 0;
static int g_bubOnScreen = 0;

/* 半角为 1、全角为 2 的"字宽单位", 用来决定气泡宽度 */
static int text_units(const WCHAR *w, int len)
{
    int i;
    int u = 0;

    for (i = 0; i < len; i++) {
        if (w[i] < 0x2E80) u += 1;
        else u += 2;
    }
    return u;
}

/* 用一张 1x1 的私有画布量真实字宽, 不污染角色/菜单的变换状态 */
static float measure_text_w(const WCHAR *w, int len)
{
    static GpBitmap *mb = NULL;
    static GpGraphics *mg = NULL;
    GpRectF box;
    GpRectF bound;
    float fallback;

    if (!g_fontUi || len <= 0) return 0.0f;
    fallback = (float)text_units(w, len) * 7.0f * g_uiScale;
    if (!mg) {
        if (GdipCreateBitmapFromScan0(1, 1, 0, GP_PIXELFORMAT_32BPP_ARGB, NULL, &mb) != GP_OK) return fallback;
        if (GdipGetImageGraphicsContext(mb, &mg) != GP_OK) return fallback;
    }
    box.X = 0.0f;
    box.Y = 0.0f;
    box.Width = 2000.0f;
    box.Height = 200.0f;
    bound.X = 0.0f;
    bound.Y = 0.0f;
    bound.Width = 0.0f;
    bound.Height = 0.0f;
    if (GdipMeasureString(mg, w, len, g_fontUi, &box, NULL, &bound, NULL, NULL) != GP_OK) return fallback;
    if (bound.Width <= 0.0f) return fallback;
    return bound.Width;
}

static int bubble_ensure_window(void)
{
    WNDCLASSEX wc;

    if (!g_bubClassReady) {
        memset(&wc, 0, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = DefWindowProc;
        wc.hInstance = GetModuleHandleA(NULL);
        wc.lpszClassName = "ZetaPetBubbleWindow";
        RegisterClassEx(&wc);
        g_bubClassReady = 1;
        g_bubWnd = CreateWindowEx(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW |
                                  WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
                                  "ZetaPetBubbleWindow", "ZetaPetBubble", WS_POPUP,
                                  0, 0, 90, 40, NULL, NULL, GetModuleHandleA(NULL), NULL);
        if (!g_bubWnd) {
            dbg_log("bubble: window creation failed");
            return 0;
        }
    }
    return g_bubWnd ? 1 : 0;
}

static void bubble_paint(int w, int h)
{
    float r;
    float pad;
    float tw;
    float bx;
    float by;
    int len;

    if (!g_bub.g) return;
    GdipResetWorldTransform(g_bub.g);
    GdipSetCompositingMode(g_bub.g, GP_COMPOSITING_SOURCE_COPY);
    GdipGraphicsClear(g_bub.g, 0x00000000);
    GdipSetCompositingMode(g_bub.g, 0);
    GdipSetSmoothingMode(g_bub.g, GP_SMOOTHING_ANTIALIAS);
    GdipSetPixelOffsetMode(g_bub.g, GP_PIXEL_OFFSET_HIGH_QUALITY);

    r = 12.0f * g_uiScale;
    GdipSetSolidFillColor(bBubble, 0xF4FFFFFF);
    round_rect(g_bub.g, bBubble, 0.0f, 0.0f, (float)w, (float)h, r);
    GdipSetSolidFillColor(bBubble, 0x8FCFE2FF);
    round_rect(g_bub.g, bBubble, 2.0f * g_uiScale, 2.0f * g_uiScale,
               (float)w - 4.0f * g_uiScale, (float)h - 4.0f * g_uiScale, r - 2.0f * g_uiScale);
    GdipSetSolidFillColor(bBubble, 0xFFFFFFFF);
    round_rect(g_bub.g, bBubble, 3.0f * g_uiScale, 3.0f * g_uiScale,
               (float)w - 6.0f * g_uiScale, (float)h - 6.0f * g_uiScale, r - 3.0f * g_uiScale);

    len = lstrlenW(g_bubbleText);
    if (len <= 0) return;
    pad = 8.0f * g_uiScale;
    tw = measure_text_w(g_bubbleText, len);
    bx = ((float)w - tw) * 0.5f;
    if (bx < pad) bx = pad;
    by = ((float)h - 14.0f * g_uiScale) * 0.5f - 1.5f * g_uiScale;
    GdipSetSolidFillColor(bText, 0xFF16233A);
    text_phys(g_bub.g, g_bubbleText, len, bx, by, tw + 12.0f, 14.0f * g_uiScale + 10.0f);
    surface_lock(&g_bub);
}

/* 每帧调用: 依据剩余时长算透明度, 贴住角色上方(上方没位置就放下方) */
static void bubble_update(double t)
{
    double age;
    int alpha;
    int w;
    int h;
    int x;
    int y;
    int vx;
    int vy;
    int vw;
    int vh;
    int len;
    int pad;

    if (!g_bubbleOn || !g_bubbleText[0]) {
        if (g_bubOnScreen && g_bubWnd) {
            ShowWindow(g_bubWnd, SW_HIDE);
            g_bubOnScreen = 0;
        }
        return;
    }

    age = t - g_bubbleStart;
    if (age > 3.8) {
        g_bubbleOn = 0;
        if (g_bubOnScreen && g_bubWnd) {
            ShowWindow(g_bubWnd, SW_HIDE);
            g_bubOnScreen = 0;
        }
        return;
    }
    alpha = 244;
    if (age > 3.2) alpha = (int)(244.0 * (3.8 - age) / 0.6);
    if (alpha < 0) alpha = 0;

    len = lstrlenW(g_bubbleText);
    if (len <= 0) return;
    if (!bubble_ensure_window()) return;

    pad = (int)(12.0f * g_uiScale);
    w = (int)(measure_text_w(g_bubbleText, len) + (float)pad * 2.0f + 4.0f);
    h = (int)(32.0f * g_uiScale);
    if (w < 90) w = 90;
    if (w > 620) w = 620;

    get_virtual_rect(&vx, &vy, &vw, &vh);
    x = g_winX + (g_winW - w) / 2;
    y = g_winY - h - (int)(6.0f * g_uiScale);
    if (y < vy) y = g_winY + g_winH + (int)(6.0f * g_uiScale);
    if (y + h > vy + vh) y = vy + vh - h;
    if (y < vy) y = vy;
    if (x < vx) x = vx;
    if (x + w > vx + vw) x = vx + vw - w;

    if (g_bub.w != w || g_bub.h != h) {
        Surface tmp;
        Surface old;
        if (!surface_create(&tmp, w, h)) {
            dbg_log("bubble: surface failed");
            return;                 /* 旧表面保留, 尺寸没变继续用 */
        }
        old = g_bub;
        g_bub = tmp;
        surface_free(&old);
    }
    bubble_paint(w, h);
    SetWindowPos(g_bubWnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    present_surface_a(g_bubWnd, &g_bub, x, y, alpha);
    g_bubOnScreen = 1;
}

static void show_bubble(const char *text)
{
    lstrcpynW(g_bubbleText, wide(text), 95);
    g_bubbleStart = now_sec();
    g_bubbleOn = 1;          /* 气泡是独立窗口 + 固定字号, 缩到多小都看得清 */
    bubble_update(g_bubbleStart);
    sync_timer();
}

/* ---------------- 提醒弹窗: 右下角常驻, 只能手动关 ----------------
   头部气泡会自己淡出, 扫一眼就没了; 这里给一个不走的窗口, 由用户点 × 关掉。
   刻意不挂任何定时器: 不自动淡出、不自动隐藏, 点开提醒面板之外的任何东西都不影响它。 */

#define TOAST_W 350
#define TOAST_H 112        /* 最小高度: 一行文案也贴合, 不留大片空白 */

static Surface g_toast;
static HWND g_toastWnd = NULL;
static WCHAR g_toastText[REM_TEXT_MAX * 2];
static WCHAR g_toastFoot[96];

static void toast_set_text(const char *text)
{
    SYSTEMTIME st;

    lstrcpynW(g_toastText, wide(text), REM_TEXT_MAX * 2 - 1);
    GetLocalTime(&st);
    wsprintfW(g_toastFoot, L"%02d:%02d%s", (int)st.wHour, (int)st.wMinute, wide(S_TOAST_FOOT));
}

/* 按给定宽度量正文折行后的真实高度, 弹窗高度跟着它走, 短文案不留空肚子 */
static float toast_body_h(float boxW)
{
    static GpBitmap *mb = NULL;
    static GpGraphics *mg = NULL;
    GpRectF box;
    GpRectF bound;
    float fb;
    int len;

    fb = 20.0f * g_uiScale;
    len = lstrlenW(g_toastText);
    if (!g_fontUi || len <= 0) return fb;
    if (!mg) {
        if (GdipCreateBitmapFromScan0(1, 1, 0, GP_PIXELFORMAT_32BPP_ARGB, NULL, &mb) != GP_OK) return fb;
        if (GdipGetImageGraphicsContext(mb, &mg) != GP_OK) return fb;
    }
    box.X = 0.0f;
    box.Y = 0.0f;
    box.Width = boxW;
    box.Height = 600.0f;
    bound.X = 0.0f;
    bound.Y = 0.0f;
    bound.Width = 0.0f;
    bound.Height = 0.0f;
    if (GdipMeasureString(mg, g_toastText, len, g_fontUi, &box, NULL, &bound, NULL, NULL) != GP_OK) return fb;
    if (bound.Height <= 0.0f) return fb;
    return bound.Height;
}

/* 一律先算成局部变量再交给 GDI+: 表达式实参在 tcc x64 下会被画到画布边缘 */
static void toast_paint_on(Surface *s, int w, int h)
{
    float ui;
    float r;
    float x0;
    float y0;
    float ww;
    float hh;
    float barX;
    float barY;
    float barW;
    float barH;
    float barR;
    float tx;
    float ty;
    float tw;
    float th;
    float bx;
    float by;
    float bw;
    float bh;
    float fx;
    float fy;
    float fw;
    float fh;
    float cx0;
    float cy0;
    float cw;
    float ax1;
    float ay1;
    float ax2;
    float ay2;
    int len;
    int tlen;
    int flen;
    WCHAR *title;

    if (!s->g) return;
    ui = g_uiScale;
    GdipResetWorldTransform(s->g);
    GdipSetCompositingMode(s->g, GP_COMPOSITING_SOURCE_COPY);
    GdipGraphicsClear(s->g, 0x00000000);
    GdipSetCompositingMode(s->g, 0);
    GdipSetSmoothingMode(s->g, GP_SMOOTHING_ANTIALIAS);
    GdipSetPixelOffsetMode(s->g, GP_PIXEL_OFFSET_HIGH_QUALITY);

    /* 白卡 + 浅蓝描边, 跟菜单同一套语言 */
    r = 14.0f * ui;
    x0 = 0.5f;
    y0 = 0.5f;
    ww = (float)w - 1.0f;
    hh = (float)h - 1.0f;
    round_rect(s->g, bToastCard, x0, y0, ww, hh, r);
    round_stroke(s->g, penToastEdge, x0, y0, ww, hh, r);

    /* 左侧琥珀色竖条: 一眼看出是"到点了" */
    barX = 14.0f * ui;
    barY = 22.0f * ui;
    barW = 4.0f * ui;
    barH = (float)h - 44.0f * ui;
    barR = 2.0f * ui;
    round_rect(s->g, bToastAccent, barX, barY, barW, barH, barR);

    /* 标题 */
    title = wide(S_TOAST_TITLE);
    tlen = lstrlenW(title);
    GdipSetSolidFillColor(bText, 0xFF16233A);
    tx = 28.0f * ui;
    ty = 14.0f * ui;
    tw = (float)w - 80.0f * ui;
    th = 24.0f * ui;
    text_phys(s->g, title, tlen, tx, ty, tw, th);

    /* 提醒正文: 交给 GDI+ 自己折行 */
    len = lstrlenW(g_toastText);
    if (len > 0) {
        bx = 28.0f * ui;
        by = 42.0f * ui;
        bw = (float)w - 56.0f * ui;
        bh = (float)h - 78.0f * ui;
        text_phys(s->g, g_toastText, len, bx, by, bw, bh);
    }

    /* 正文和页脚之间一条发丝线, 层次才立得住 */
    ax1 = 28.0f * ui;
    ay1 = (float)h - 38.0f * ui;
    ax2 = (float)w - 28.0f * ui;
    ay2 = ay1;
    line_stroke(s->g, penToastEdge, ax1, ay1, ax2, ay2);

    /* 底部: 到点时间 + 手动关闭提示 */
    flen = lstrlenW(g_toastFoot);
    if (flen > 0) {
        GdipSetSolidFillColor(bText, 0xFF7A8899);
        fx = 28.0f * ui;
        fy = (float)h - 30.0f * ui;
        fw = (float)w - 56.0f * ui;
        fh = 20.0f * ui;
        text_phys(s->g, g_toastFoot, flen, fx, fy, fw, fh);
        GdipSetSolidFillColor(bText, 0xFF16233A);
    }

    /* 右上角关闭叉 */
    cx0 = (float)w - 34.0f * ui;
    cy0 = 16.0f * ui;
    cw = 14.0f * ui;
    ax1 = cx0;
    ay1 = cy0;
    ax2 = cx0 + cw;
    ay2 = cy0 + cw;
    line_stroke(s->g, penToastX, ax1, ay1, ax2, ay2);
    ax1 = cx0 + cw;
    ay1 = cy0;
    ax2 = cx0;
    ay2 = cy0 + cw;
    line_stroke(s->g, penToastX, ax1, ay1, ax2, ay2);

    surface_lock(s);     /* GDI+ 画完必须回写 DIB, 否则 bits 全透明(踩过一次) */
}

static LRESULT CALLBACK toast_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    RECT rc;
    int mx;
    int my;
    int hot;

    switch (msg) {
    case WM_LBUTTONUP:
        GetClientRect(hwnd, &rc);
        mx = LP_X(lp);
        my = LP_Y(lp);
        hot = (int)(44.0f * g_uiScale);
        /* 只认右上角 × 附近 44px 热区: 正文点不点都不影响, 免得误关 */
        if (mx >= rc.right - hot && my <= hot) {
            ShowWindow(hwnd, SW_HIDE);
            dbg_log("toast: closed by user");
        }
        return 0;
    case WM_RBUTTONUP:
        ShowWindow(hwnd, SW_HIDE);
        dbg_log("toast: closed by user");
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

static int toast_ensure_window(void)
{
    WNDCLASSEX wc;
    int w;
    int h;

    if (g_toastWnd) return 1;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = toast_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "ZetaPetToastWindow";
    RegisterClassEx(&wc);
    w = (int)((float)TOAST_W * g_uiScale + 0.5f);
    h = (int)((float)TOAST_H * g_uiScale + 0.5f);
    g_toastWnd = CreateWindowEx(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                "ZetaPetToastWindow", "ZetaPetToast", WS_POPUP,
                                0, 0, w, h, NULL, NULL, GetModuleHandleA(NULL), NULL);
    if (!g_toastWnd) {
        dbg_log("toast: window creation failed");
        return 0;
    }
    return 1;
}

/* 贴到宠物所在屏幕的右下角; 已经在弹就换内容并顶到最前, 不叠一串窗口 */
static void show_reminder_toast(const char *text)
{
    int w;
    int h;
    int x;
    int y;
    int vx;
    int vy;
    int vw;
    int vh;
    Surface tmp;
    Surface old;

    float bodyH;

    if (!toast_ensure_window()) return;
    toast_set_text(text);
    w = (int)((float)TOAST_W * g_uiScale + 0.5f);
    bodyH = toast_body_h((float)w - 56.0f * g_uiScale);
    h = (int)(bodyH + 90.0f * g_uiScale + 0.5f);         /* 42 上边 + 42 下边 + 余量 */
    if (h < (int)((float)TOAST_H * g_uiScale + 0.5f)) h = (int)((float)TOAST_H * g_uiScale + 0.5f);
    if (g_toast.w != w || g_toast.h != h) {
        if (!surface_create(&tmp, w, h)) {
            dbg_log("toast: surface failed");
            return;
        }
        old = g_toast;
        g_toast = tmp;
        surface_free(&old);
    }
    toast_paint_on(&g_toast, w, h);
    if (!work_rect_at(g_winX + g_winW / 2, g_winY + g_winH / 2, &vx, &vy, &vw, &vh)) {
        get_virtual_rect(&vx, &vy, &vw, &vh);
    }
    x = vx + vw - w - (int)(14.0f * g_uiScale);
    y = vy + vh - h - (int)(14.0f * g_uiScale);
    if (x < vx) x = vx;
    if (y < vy) y = vy;
    SetWindowPos(g_toastWnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    present_surface_a(g_toastWnd, &g_toast, x, y, 250);
    dbg_log("toast: reminder shown");
}

static void start_tap(void)
{
    g_pressOn = 1;
    g_pressStart = now_sec();
    show_bubble(FB_TAP[rand() % 3]);
}

static void start_interaction(int kind, const char **fb)
{
    g_animKind = kind;
    g_animStart = now_sec();
    show_bubble(fb[rand() % 3]);
}

/* 久坐提醒: 到点且用户还在电脑前才打扰, 离开过就顺延 */
static void tick_rest(int force)
{
    double t;

    t = now_sec();
    if (g_nextRest <= 0.0) g_nextRest = t + g_restPeriod;
    if (!force && t < g_nextRest) return;
    if (force || (g_restOn && user_active())) {
        start_interaction(2, FB_REST);
        g_restCount++;
    }
    g_nextRest = t + g_restPeriod;
}

/* 动画期 25fps；彻底静止时冻结呼吸并降到 1fps, 空闲不烧 CPU */
static void sync_timer(void)
{
    int want;

    if (!g_hwnd) return;
    g_idle = (g_animKind || g_pressOn || g_bubbleOn || g_blinkOn || g_dragging || g_behKind || g_microOn) ? 0 : 1;
    want = g_idle ? 1000 : 40;
    if (g_dragging) want = 16;   /* 拖动时按 60fps 出帧, 手感才跟得上 */
    if (want != g_timerMs) {
        g_timerMs = want;
        SetTimer(g_hwnd, 1, (UINT)want, NULL);
    }
}

static void clamp_to_screen(void)
{
    int vx;
    int vy;
    int vw;
    int vh;

    get_virtual_rect(&vx, &vy, &vw, &vh);
    if (g_winX > vx + vw - g_winW) g_winX = vx + vw - g_winW;
    if (g_winY > vy + vh - g_winH) g_winY = vy + vh - g_winH;
    if (g_winX < vx) g_winX = vx;
    if (g_winY < vy) g_winY = vy;
}

static void snap_to_edge(void)
{
    int vx;
    int vy;
    int vw;
    int vh;
    int edge;

    get_virtual_rect(&vx, &vy, &vw, &vh);
    edge = 14;
    if (g_winX < vx + edge) g_winX = vx;
    else if (g_winX + g_winW > vx + vw - edge) g_winX = vx + vw - g_winW;
    if (g_winY < vy + edge) g_winY = vy;
    else if (g_winY + g_winH > vy + vh - edge) g_winY = vy + vh - g_winH;
}

/* ---------------- 自主行为 ---------------- */

/* 掉落点是否空白桌面: 把自己暂时藏起来, 用 WindowFromPoint 命中测试看落点是什么。
   点穿透窗口(气泡/悬浮球)、不可点命中的 cloaked 幽灵窗口天然会被跳过;
   命中桌面层 (Progman/WorkerW 及其子层) 就是空白。旧方案(枚举顶层窗口求交集)
   会被输入法/安全软件的全屏隐形窗误判, 导致竹蜻蜓永远不触发, 已废弃。
   hide/show 同步执行, 不跨 DWM 合成帧, 无可见闪烁。 */
static int desktop_empty_at(int sx, int sy)
{
    POINT pt;
    HWND h;
    HWND root;
    char cls[32];

    pt.x = sx;
    pt.y = sy;
    ShowWindow(g_hwnd, SW_HIDE);
    h = WindowFromPoint(pt);
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    if (!h) return 1;
    root = GetAncestor(h, GA_ROOT);   /* 子层桌面的图标窗口 -> 根是 Progman/WorkerW */
    if (!root) root = h;
    GetClassNameA(root, cls, sizeof(cls));
    if (!lstrcmpA(cls, "Progman") || !lstrcmpA(cls, "WorkerW")) return 1;
    /* 子层桌面的直接命中也算空白 */
    GetClassNameA(h, cls, sizeof(cls));
    if (!lstrcmpA(cls, "Progman") || !lstrcmpA(cls, "WorkerW") ||
        !lstrcmpA(cls, "SHELLDLL_DefView")) return 1;
    return 0;
}

/* 行为期间窗口位置变了要带着气泡走 */
static void beh_move_window(void)
{
    clamp_to_screen();
    SetWindowPos(g_hwnd, NULL, g_winX, g_winY, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    if (g_bubbleOn) bubble_update(now_sec());
}

static void beh_copter_start(void)
{
    g_behKind = BEH_COPTER;
    g_behStart = now_sec();
    show_bubble(FB_COPTER[rand() % 3]);
    sync_timer();
}

static void beh_climb_start(void)
{
    g_behKind = BEH_CLIMB;
    g_behStart = now_sec();
    show_bubble(FB_CLIMB[rand() % 3]);
    sync_timer();
}

static void beh_charge_start(void)
{
    int vx, vy, vw, vh;
    int cornerR, cornerL;
    int cx = g_winX + g_winW / 2;

    if (!work_rect_at(cx, g_winY + g_winH / 2, &vx, &vy, &vw, &vh))
        get_virtual_rect(&vx, &vy, &vw, &vh);
    cornerR = vx + vw - g_winW - 4;
    cornerL = vx + 4;
    if (abs(cornerR - g_winX) < 80) cornerR = cornerL;   /* 已经在右下就换左下 */
    g_behHomeX = g_winX;
    g_behHomeY = g_winY;
    g_behTx = cornerR;
    g_behTy = vy + vh - g_winH;
    g_behKind = BEH_WALKOUT;
    g_behStart = now_sec();
    show_bubble(FB_WALK[rand() % 3]);
    sync_timer();
}

static void beh_cancel(void)
{
    if (g_behKind != BEH_NONE) {
        g_behKind = BEH_NONE;
        sync_timer();
    }
}

/* 松手落点分类: 左右墙边 -> 爬墙; 空白桌面 -> 竹蜻蜓; 其余不动 */
static void beh_after_drop(int sx, int sy)
{
    int vx, vy, vw, vh;

    get_virtual_rect(&vx, &vy, &vw, &vh);
    if (g_winX <= vx + 24 || g_winX + g_winW >= vx + vw - 24) {
        beh_climb_start();
        return;
    }
    if (desktop_empty_at(sx, sy)) beh_copter_start();
}

/* 随机小动作: 不带台词的安静小互动 (发光/挥手/左顾右盼) */
static void tick_autonomy(double t)
{
    if (g_behKind != BEH_NONE || g_dragging) return;
    if (g_nextIdleAct <= 0.0) g_nextIdleAct = t + 12.0 + (double)(rand() % 20);
    if (t >= g_nextIdleAct) {
        static const int acts[8] = { 1, 3, 4, 5, 5, 6, 7, 8 };
        g_animKind = acts[rand() % 8];
        g_animStart = t;
        g_nextIdleAct = t + 18.0 + (double)(rand() % 45);
    }
    /* 空闲微动画: 每 5~9 秒来一段 1.5s 的摆臂 + 呼吸, 中间隔开避免机械感 */
    if (g_nextMicro <= 0.0) g_nextMicro = t + 5.0;
    if (!g_microOn && t >= g_nextMicro) {
        g_microOn = 1;
        g_microStart = t;
        g_nextMicro = t + 5.0 + (double)(rand() % 5);
        if (g_verbose) dbg_log("micro: start");
        sync_timer();
    }

    if (g_nextCharge <= 0.0) g_nextCharge = t + 90.0 + (double)(rand() % 300);
    if (t >= g_nextCharge) {
        g_nextCharge = t + 180.0 + (double)(rand() % 300);
        beh_charge_start();
    }
}

/* 每帧推进自主行为; 返回 1 表示行为结束 */
static void tick_behavior(double t)
{
    double dt;
    int step;

    if (g_behKind == BEH_NONE) {
        tick_autonomy(t);
        return;
    }
    dt = t - g_behStart;
    switch (g_behKind) {
    case BEH_COPTER:
        /* 0~0.9s 上升, 0.9~2.7s 悬停(呼吸在渲染里), 2.7~3.6s 降落 */
        if (dt < 0.9) { g_winY -= 2; beh_move_window(); }
        else if (dt >= 2.7 && dt < 3.6) { g_winY += 2; beh_move_window(); }
        else if (dt >= 3.6) {
            g_behKind = BEH_NONE;
            clamp_to_screen();
            config_save();
            sync_timer();
        }
        break;
    case BEH_CLIMB:
        /* 最多爬 1.8s / 到屏幕上沿 1/4 处停, 留在墙上 */
        {
            int vx, vy, vw, vh;
            get_virtual_rect(&vx, &vy, &vw, &vh);
            if (dt < 1.8 && g_winY > vy + vh / 4) {
                g_winY -= 3;
                beh_move_window();
            } else {
                g_behKind = BEH_NONE;
                config_save();
                sync_timer();
            }
        }
        break;
    case BEH_WALKOUT:
        step = (abs(g_behTx - g_winX) + abs(g_behTy - g_winY)) / 40;
        if (step < 3) step = 3;
        if (abs(g_behTx - g_winX) > step) g_winX += (g_behTx > g_winX) ? step : -step;
        else g_winX = g_behTx;
        if (abs(g_behTy - g_winY) > step) g_winY += (g_behTy > g_winY) ? step : -step;
        else g_winY = g_behTy;
        beh_move_window();
        if (g_winX == g_behTx && g_winY == g_behTy) {
            g_behKind = BEH_CHARGE;
            g_behStart = t;
        }
        break;
    case BEH_CHARGE:
        if (dt >= 8.0) {
            g_behKind = BEH_WALKBACK;
            g_behStart = t;
            show_bubble(FB_CHARGE[rand() % 3]);
        }
        break;
    case BEH_WALKBACK:
        step = (abs(g_behHomeX - g_winX) + abs(g_behHomeY - g_winY)) / 40;
        if (step < 3) step = 3;
        if (abs(g_behHomeX - g_winX) > step) g_winX += (g_behHomeX > g_winX) ? step : -step;
        else g_winX = g_behHomeX;
        if (abs(g_behHomeY - g_winY) > step) g_winY += (g_behHomeY > g_winY) ? step : -step;
        else g_winY = g_behHomeY;
        beh_move_window();
        if (g_winX == g_behHomeX && g_winY == g_behHomeY) {
            g_behKind = BEH_NONE;
            sync_timer();
        }
        break;
    }
}

/* 滚轮调大小: 以右下角为锚点缩放, 然后立即重画 */
static void apply_scale_delta(float delta)
{
    int oldW;
    int oldH;
    float before;
    char buf[96];
    Surface tmp;
    Surface old;

    before = g_userScale;
    g_userScale += delta;
    if (g_userScale < 0.25f) g_userScale = 0.25f;
    if (g_userScale > 2.2f) g_userScale = 2.2f;
    if (g_userScale == before) return;
    oldW = g_winW;
    oldH = g_winH;
    compute_scale();
    if (!surface_create(&tmp, g_winW, g_winH)) {
        /* 新表面建不出来: 回滚缩放, 旧表面还在, 不会空窗 */
        g_userScale = before;
        compute_scale();
        dbg_log("zoom: surface create failed");
        return;
    }
    old = g_pet;                /* 旧句柄搬到 old, 新表面接管 g_pet, 再释放旧的 */
    g_pet = tmp;
    surface_free(&old);
    g_winX += oldW - g_winW;
    g_winY += oldH - g_winH;
    clamp_to_screen();
    SetWindowPos(g_hwnd, HWND_TOPMOST, g_winX, g_winY, g_winW, g_winH, SWP_NOACTIVATE);
    render_scene(now_sec());
    present();
    bubble_update(now_sec());
    sync_timer();
    sprintf(buf, "zoom: user=%.2f scale=%.2f win=%dx%d", g_userScale, g_scale, g_winW, g_winH);
    dbg_log(buf);
    config_save();
}

/* ---------------- 自绘圆角菜单 ---------------- */

typedef struct {
    int cmd;                 /* 0 = 分隔线 */
    const char *label;
} MenuRow;

/* 主菜单只放组入口和三个常用命令, 具体互动收进子页 */
static const MenuRow M_MAIN[] = {
    { IDM_GROUP_ACT, S_MENU_GROUP_ACT },
    { IDM_GROUP_LOOK, S_MENU_GROUP_LOOK },
    { IDM_GROUP_REMIND, S_MENU_GROUP_REMIND },
    { IDM_GROUP_SET, S_MENU_GROUP_SET },
    { IDM_GROUP_QUICK, S_MENU_QUICK },
    { IDM_GROUP_GAME, S_MENU_GROUP_GAME },
    { IDM_NOTE, S_MENU_NOTE },
    { IDM_HIDE, S_MENU_HIDE },
    { 0, "" },
    { IDM_QUIT, S_MENU_QUIT }
};
static const MenuRow M_ACT[] = {
    { IDM_CHARGE, S_MENU_CHARGE },
    { IDM_POLISH, S_MENU_POLISH },
    { IDM_CALIBRATE, S_MENU_CALIBRATE },
    { IDM_SCAN, S_MENU_SCAN },
    { 0, "" },
    { IDM_BACK, S_MENU_BACK }
};
/* 外观页: 造型只有一种, 这里换的是配色. 直接摆名字, 点一下就到那套 */
static const MenuRow M_LOOK[] = {
    { IDM_SKIN_BASE + 0, S_SKIN1 },
    { IDM_SKIN_BASE + 1, S_SKIN2 },
    { IDM_SKIN_BASE + 2, S_SKIN3 },
    { IDM_SKIN_BASE + 3, S_SKIN4 },
    { 0, "" },
    { IDM_BACK, S_MENU_BACK }
};
static const MenuRow M_REMIND[] = {
    { IDM_TIMER, S_MENU_TIMER },
    { IDM_REST, S_MENU_REST },
    { 0, "" },
    { IDM_BACK, S_MENU_BACK }
};
static const MenuRow M_SET[] = {
    { IDM_AUTORUN, S_MENU_AUTORUN },
    { IDM_ABOUT, S_MENU_ABOUT },
    { 0, "" },
    { IDM_BACK, S_MENU_BACK }
};
/* 小游戏: 一行一款, 点开就是独立的游戏窗口 */
static const MenuRow M_GAME[] = {
    { IDM_GAME_BASE + 0, S_GAME_2048 },
    { IDM_GAME_BASE + 1, S_GAME_PUZ },
    { IDM_GAME_BASE + 2, S_GAME_SOKO },
    { IDM_GAME_BASE + 3, S_GAME_PIPE },
    { IDM_GAME_BASE + 4, S_GAME_MEMO },
    { IDM_GAME_BASE + 5, S_GAME_MINE },
{ IDM_GAME_BASE + 6, S_GAME_MATCH },
{ IDM_GAME_BASE + 7, S_GAME_TETRIS },
{ IDM_GAME_BASE + 8, S_GAME_LINK },
{ IDM_GAME_BASE + 9, S_GAME_RUSH },
{ IDM_GAME_BASE + 10, S_GAME_SUDOKU },
    { 0, "" },
    { IDM_BACK, S_MENU_BACK }
};

/* 注册一个扩展菜单命令: id 必须 >= IDM_EXT_BASE, label 是 UTF-8, run 是回调。
   注册后自动出现在菜单末尾, 不需要动 run_menu_command 的 switch。 */
static int pet_register_cmd(int id, const char *label, void (*run)(void))
{
    if (!label || !run || id < IDM_EXT_BASE || g_extCount >= MAX_EXT_CMDS) return 0;
    g_extCmds[g_extCount].id = id;
    g_extCmds[g_extCount].label = label;
    g_extCmds[g_extCount].run = run;
    g_extCount++;
    return 1;
}

/* ---------------- 自绘圆角菜单: 主列 + hover 级联子列 ----------------
   一个窗口画两列: 主列常驻, 子列在 hover 到一级组时展开.
   贴工作区右边界放不下时, 子列整列翻到左边; 方向在一次右键会话里只定一次,
   不来回翻(整块菜单瞬移比"子列在左边"难受得多). 子列不再需要"返回上级". */

/* ---------------- 快捷: 新建常用文件 / 启动常用软件 ----------------
   探测全走注册表, 不猜:
   1) 后缀在 ShellNew 下挂了 FileName 模板或 NullFile -> 系统右键"新建"里就有它;
   2) App Paths 的 default 值 -> 这个名字确实能被 ShellExecute 起来。
      WPS 会把 winword.exe / excel.exe 的 App Paths 指到自己(wps.exe / et.exe),
      所以显示名按"真实目标文件"定, 免得菜单写着 Word 却开出 WPS;
   3) 没有 ShellNew 模板时(新版 Office/WPS 常常不注册它), 自己写一份最小 OOXML
      空文档: 标准 zip + XML, Word/WPS 都能直接打开。 */

#define QUICK_MAX 20            /* 新建入口 + 分类入口/自定义 + 自动探测 + 记事本 + 管理, 上限 20 行 */

typedef struct { const char *ext; const char *label; const char *base; int cmd;
                 const char *exe1; const char *exe2; const char *gen; } NewDef;
typedef struct { const char *exe; int cmd; } AppDef;

static const NewDef NEW_DEFS[] = {
    { ".docx", S_NEW_DOCX, S_NEWNAME_DOCX, IDM_NEW_BASE + 0, "winword.exe",  "wps.exe", "docx" },
    { ".xlsx", S_NEW_XLSX, S_NEWNAME_XLSX, IDM_NEW_BASE + 1, "excel.exe",    "et.exe",  "xlsx" },
    { ".pptx", S_NEW_PPTX, S_NEWNAME_PPTX, IDM_NEW_BASE + 2, "powerpnt.exe", "wpp.exe", "" },
    { ".txt",  S_NEW_TXT,  S_NEWNAME_TXT,  IDM_NEW_BASE + 3, NULL, NULL, "txt" },
    { ".md",   S_NEW_MD,   S_NEWNAME_MD,   IDM_NEW_BASE + 4, NULL, NULL, "txt" },
};
#define NEW_DEF_COUNT ((int)(sizeof(NEW_DEFS) / sizeof(NEW_DEFS[0])))

static const AppDef APP_DEFS[] = {
    { "winword.exe",  IDM_APP_BASE + 0 },
    { "excel.exe",    IDM_APP_BASE + 1 },
    { "powerpnt.exe", IDM_APP_BASE + 2 },
    { "wps.exe",      IDM_APP_BASE + 3 },
    { "et.exe",       IDM_APP_BASE + 4 },
};
#define APP_DEF_COUNT ((int)(sizeof(APP_DEFS) / sizeof(APP_DEFS[0])))

static MenuRow g_qrows[QUICK_MAX];
static char g_qlabels[QUICK_MAX][64];
static char g_qlaunch[QUICK_MAX][MAX_PATH];
static int g_qcount = 0;
static int g_qnew = 0;
static int g_qapp = 0;
static char g_lastNewPath[MAX_PATH];

/* 读注册表字符串(默认值用 name = ""); 64 位进程补一遍 32 位视图, 否则看不到 32 位装的 WPS */
static int reg_read_str(HKEY root, const char *sub, const char *name, char *out, int n)
{
    HKEY h;
    DWORD cb;
    int ok;
    int pass;

    out[0] = 0;
    ok = 0;
    for (pass = 0; pass < 2; pass++) {
        DWORD flags = KEY_READ;
        if (pass == 1) flags |= KEY_WOW64_32KEY;
        if (RegOpenKeyExA(root, sub, 0, flags, &h) != ERROR_SUCCESS) continue;
        cb = (DWORD)n - 1;
        if (RegQueryValueExA(h, name, NULL, NULL, (LPBYTE)out, &cb) == ERROR_SUCCESS) {
            if (cb < (DWORD)n) out[cb] = 0; else out[n - 1] = 0;
            ok = 1;
            RegCloseKey(h);
            break;
        }
        RegCloseKey(h);
    }
    return ok;
}

static int file_exists(const char *path)
{
    return (path && path[0] && GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES);
}

/* ShellNew 里可能写绝对路径, 也可能只写模板文件名; 后者去 Windows 模板目录找 */
static void resolve_template(const char *name, char *out, int n)
{
    char buf[MAX_PATH];
    char full[MAX_PATH];

    out[0] = 0;
    if (!name || !name[0]) return;
    ExpandEnvironmentStringsA(name, buf, MAX_PATH);
    if (file_exists(buf)) { strncpy(out, buf, n - 1); out[n - 1] = 0; return; }
    if (strchr(name, '\\')) return;                  /* 写的是路径但文件不在了 */
    ExpandEnvironmentStringsA("%APPDATA%\\Microsoft\\Windows\\Templates\\", buf, MAX_PATH);
    if (buf[0]) {
        sprintf(full, "%s%s", buf, name);
        if (file_exists(full)) { strncpy(out, full, n - 1); out[n - 1] = 0; return; }
    }
    ExpandEnvironmentStringsA("%USERPROFILE%\\Templates\\", buf, MAX_PATH);
    if (buf[0]) {
        sprintf(full, "%s%s", buf, name);
        if (file_exists(full)) { strncpy(out, full, n - 1); out[n - 1] = 0; }
    }
}

/* 后缀能不能"新建": 1 = 能; tmpl 给出模板路径(空表示该建空文件) */
static int shellnew_probe(const char *ext, char *tmpl, int tn)
{
    char key[220];
    char buf[MAX_PATH];
    char prog[220];
    HKEY root;
    int i;

    if (tmpl && tn > 0) tmpl[0] = 0;
    for (i = 0; i < 2; i++) {
        root = (i == 0) ? HKEY_CURRENT_USER : HKEY_LOCAL_MACHINE;
        sprintf(key, "Software\\Classes\\%s\\ShellNew", ext);
        if (reg_read_str(root, key, "FileName", buf, MAX_PATH)) {
            if (tmpl) resolve_template(buf, tmpl, tn);
            return 1;
        }
        if (reg_read_str(root, key, "NullFile", buf, MAX_PATH)) return 1;
    }
    /* Office/WPS 常把 ShellNew 挂在 ProgID 上, 而 ProgID 是后缀的默认值 */
    for (i = 0; i < 2; i++) {
        root = (i == 0) ? HKEY_CURRENT_USER : HKEY_LOCAL_MACHINE;
        sprintf(key, "Software\\Classes\\%s", ext);
        prog[0] = 0;
        if (!reg_read_str(root, key, "", prog, MAX_PATH) || !prog[0]) continue;
        sprintf(key, "Software\\Classes\\%s\\ShellNew", prog);
        if (reg_read_str(root, key, "FileName", buf, MAX_PATH)) {
            if (tmpl) resolve_template(buf, tmpl, tn);
            return 1;
        }
        if (reg_read_str(root, key, "NullFile", buf, MAX_PATH)) return 1;
    }
    return 0;
}

/* App Paths 里查 exe 的真实目标(去掉引号) */
static int app_path_get(const char *exe, char *out, int n)
{
    char key[220];

    out[0] = 0;
    sprintf(key, "Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\%s", exe);
    if (reg_read_str(HKEY_LOCAL_MACHINE, key, "", out, n) && out[0]) return 1;
    if (reg_read_str(HKEY_CURRENT_USER, key, "", out, n) && out[0]) return 1;
    return 0;
}

static int app_installed(const char *exe)
{
    char path[MAX_PATH];

    return app_path_get(exe, path, MAX_PATH);
}

static const char *path_base(const char *path)
{
    const char *p;

    p = strrchr(path, '\\');
    return p ? p + 1 : path;
}

static int path_has(const char *path, const char *needle)
{
    int i;
    int j;
    char c;

    for (i = 0; path[i]; i++) {
        for (j = 0; needle[j]; j++) {
            c = path[i + j];
            if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
            if (c != needle[j]) break;
        }
        if (!needle[j]) return 1;
    }
    return 0;
}

/* 文件名比较(不分大小写) */
static int name_eq(const char *a, const char *b)
{
    int i;

    for (i = 0; a[i] && b[i]; i++) {
        char c = a[i];
        char d = b[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (d >= 'A' && d <= 'Z') d = (char)(d - 'A' + 'a');
        if (c != d) return 0;
    }
    return a[i] == b[i];
}

/* ---- 最小 OOXML: zip 用 store(不压缩), 不需要压缩库 ---- */
typedef struct { const char *name; const char *data; int len; unsigned crc; unsigned off; } ZipEnt;

static unsigned crc32_buf(const unsigned char *p, int n)
{
    unsigned c;
    int i;
    int k;

    c = 0xFFFFFFFFu;
    for (i = 0; i < n; i++) {
        c ^= (unsigned)p[i];
        for (k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
    }
    return c ^ 0xFFFFFFFFu;
}

static void wr16(FILE *f, unsigned v)
{
    fputc((int)(v & 0xFF), f);
    fputc((int)((v >> 8) & 0xFF), f);
}

static void wr32(FILE *f, unsigned v)
{
    wr16(f, v & 0xFFFFu);
    wr16(f, (v >> 16) & 0xFFFFu);
}

static int zip_make(const char *path, ZipEnt *ents, int n)
{
    FILE *f;
    int i;
    unsigned off;
    unsigned cdStart;
    unsigned cdSize;

    f = fopen(path, "wb");
    if (!f) return 0;
    off = 0;
    for (i = 0; i < n; i++) {
        ents[i].crc = crc32_buf((const unsigned char *)ents[i].data, ents[i].len);
        ents[i].off = off;
        wr32(f, 0x04034b50u);           /* 本地文件头 */
        wr16(f, 20);
        wr16(f, 0x0800);                /* 名字按 UTF-8 */
        wr16(f, 0);                     /* store */
        wr16(f, 0);
        wr16(f, 0x5021);                /* 日期 2020-01-01 */
        wr32(f, ents[i].crc);
        wr32(f, (unsigned)ents[i].len);
        wr32(f, (unsigned)ents[i].len);
        wr16(f, (unsigned)strlen(ents[i].name));
        wr16(f, 0);
        fwrite(ents[i].name, 1, (size_t)strlen(ents[i].name), f);
        fwrite(ents[i].data, 1, (size_t)ents[i].len, f);
        off += 30u + (unsigned)strlen(ents[i].name) + (unsigned)ents[i].len;
    }
    cdStart = off;
    for (i = 0; i < n; i++) {
        wr32(f, 0x02014b50u);           /* 中央目录 */
        wr16(f, 20);
        wr16(f, 20);
        wr16(f, 0x0800);
        wr16(f, 0);
        wr16(f, 0);
        wr16(f, 0x5021);
        wr32(f, ents[i].crc);
        wr32(f, (unsigned)ents[i].len);
        wr32(f, (unsigned)ents[i].len);
        wr16(f, (unsigned)strlen(ents[i].name));
        wr16(f, 0);
        wr16(f, 0);
        wr16(f, 0);
        wr16(f, 0);
        wr32(f, 0);
        wr32(f, ents[i].off);
        fwrite(ents[i].name, 1, (size_t)strlen(ents[i].name), f);
        off += 46u + (unsigned)strlen(ents[i].name);
    }
    cdSize = off - cdStart;
    wr32(f, 0x06054b50u);               /* 中央目录结束 */
    wr16(f, 0);
    wr16(f, 0);
    wr16(f, (unsigned)n);
    wr16(f, (unsigned)n);
    wr32(f, cdSize);
    wr32(f, cdStart);
    wr16(f, 0);
    fclose(f);
    return 1;
}

/* ---- 最小空文档的三/五个 part ---- */
static const char *X_DOCX_CT =
"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
"<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
"<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
"<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
"<Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
"</Types>";
static const char *X_RELS =
"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
"<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/>"
"</Relationships>";
static const char *X_DOC =
"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
"<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
"<w:body><w:p/><w:sectPr><w:pgSz w:w=\"11906\" w:h=\"16838\"/>"
"<w:pgMar w:top=\"1440\" w:right=\"1800\" w:bottom=\"1440\" w:left=\"1800\"/></w:sectPr></w:body>"
"</w:document>";

static const char *X_XLSX_CT =
"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
"<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
"<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
"<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
"<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
"<Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>"
"</Types>";
static const char *X_XLSX_RELS =
"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
"<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>"
"</Relationships>";
static const char *X_WB =
"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
"<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
"xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
"<sheets><sheet name=\"Sheet1\" sheetId=\"1\" r:id=\"rId1\"/></sheets></workbook>";
static const char *X_WB_RELS =
"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
"<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet1.xml\"/>"
"</Relationships>";
static const char *X_SHEET =
"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
"<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\"><sheetData/></worksheet>";

/* 按 gen 写一份最小空文档; 失败返回 0 */
static int ooxml_new(const char *gen, const char *path)
{
    ZipEnt z[5];
    int n;

    n = 0;
    if (strcmp(gen, "docx") == 0) {
        z[0].name = "[Content_Types].xml"; z[0].data = X_DOCX_CT;
        z[1].name = "_rels/.rels";         z[1].data = X_RELS;
        z[2].name = "word/document.xml";   z[2].data = X_DOC;
        n = 3;
    } else if (strcmp(gen, "xlsx") == 0) {
        z[0].name = "[Content_Types].xml";     z[0].data = X_XLSX_CT;
        z[1].name = "_rels/.rels";             z[1].data = X_XLSX_RELS;
        z[2].name = "xl/workbook.xml";         z[2].data = X_WB;
        z[3].name = "xl/_rels/workbook.xml.rels"; z[3].data = X_WB_RELS;
        z[4].name = "xl/worksheets/sheet1.xml"; z[4].data = X_SHEET;
        n = 5;
    } else {
        return 0;
    }
    while (n > 0) {
        n--;
        z[n].len = (int)strlen(z[n].data);
    }
    n = (strcmp(gen, "docx") == 0) ? 3 : 5;
    return zip_make(path, z, n);
}

/* 这一项能不能用来"新建": 有模板 / 有能生成的最小文档 / 是纯文本 */
static int new_capable(int idx, char *mode)
{
    const NewDef *d;

    d = &NEW_DEFS[idx];
    *mode = 0;
    if (shellnew_probe(d->ext, NULL, 0)) { *mode = 's'; return 1; }   /* ShellNew 模板 */
    if (strcmp(d->gen, "txt") == 0) { *mode = 'e'; return 1; }        /* 纯文本: 空文件即可 */
    if (d->gen[0] && ((d->exe1 && app_installed(d->exe1)) ||
                      (d->exe2 && app_installed(d->exe2)))) {
        *mode = 'g';                                                  /* 自己写最小 OOXML */
        return 1;
    }
    return 0;
}

static int desktop_dir(char *out, int n)
{
    out[0] = 0;
    if (reg_read_str(HKEY_CURRENT_USER,
                     "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders",
                     "Desktop", out, n) && out[0]) return 1;
    ExpandEnvironmentStringsA("%USERPROFILE%\\Desktop", out, n);
    return out[0] != 0;
}

/* 拼宽字符路径: 目录来自注册表, 是 ANSI(GBK) 字节; 文件名是我们自己的 UTF-8 */
static void wcat(WCHAR *dst, const WCHAR *src, int n)
{
    int i;

    i = 0;
    while (dst[i] && i < n - 1) i++;
    while (src[0] && i < n - 1) { dst[i] = src[0]; i++; src++; }
    dst[i] = 0;
}

static void build_wpath(const char *dir, const char *name, WCHAR *out, int n)
{
    WCHAR wn[96];

    out[0] = 0;
    MultiByteToWideChar(CP_ACP, 0, dir, -1, out, n);
    MultiByteToWideChar(CP_UTF8, 0, name, -1, wn, 96);
    wcat(out, L"\\", n);
    wcat(out, wn, n);
}

static int wfile_exists(const WCHAR *p)
{
    return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
}

static void quick_new_file(int idx)
{
    const NewDef *d;
    char dir[MAX_PATH];
    char name[128];
    char tmp[MAX_PATH];
    char tmpfile[MAX_PATH];
    char buf[256];
    WCHAR wpath[MAX_PATH];
    WCHAR wtmpl[MAX_PATH];
    WCHAR wtmp[MAX_PATH];
    char mode;
    HANDLE hf;
    int i;
    int made;

    if (idx < 0 || idx >= NEW_DEF_COUNT) return;
    d = &NEW_DEFS[idx];
    if (!new_capable(idx, &mode)) { show_bubble(S_FB_NEW_FAIL); return; }
    if (!desktop_dir(dir, MAX_PATH)) { show_bubble(S_FB_NEW_FAIL); return; }
    for (i = 1; i < 100; i++) {
        if (i == 1) sprintf(name, "%s%s", d->base, d->ext);
        else sprintf(name, "%s (%d)%s", d->base, i, d->ext);
        build_wpath(dir, name, wpath, MAX_PATH);
        if (!wfile_exists(wpath)) break;
    }
    made = 0;
    /* 1) 有模板就照资源管理器的做法复制 */
    if (mode == 's' && shellnew_probe(d->ext, tmp, MAX_PATH) && tmp[0]) {
        MultiByteToWideChar(CP_ACP, 0, tmp, -1, wtmpl, MAX_PATH);
        if (CopyFileW(wtmpl, wpath, FALSE)) made = 1;
    }
    /* 2) 没有模板: .docx/.xlsx 自己写最小 OOXML(先写临时 ASCII 路径再改名过去) */
    if (!made && d->gen[0] && strcmp(d->gen, "txt") != 0) {
        GetTempPathA(MAX_PATH, tmp);
        sprintf(tmpfile, "%sdeskpet_new%d%s", tmp, (int)GetTickCount(), d->ext);
        if (ooxml_new(d->gen, tmpfile)) {
            MultiByteToWideChar(CP_ACP, 0, tmpfile, -1, wtmp, MAX_PATH);
            if (CopyFileW(wtmp, wpath, FALSE)) made = 1;
            DeleteFileA(tmpfile);
        }
    }
    /* 3) 纯文本: 空文件就是合法文件 */
    if (!made && strcmp(d->gen, "txt") == 0) {
        hf = CreateFileW(wpath, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hf != INVALID_HANDLE_VALUE) { CloseHandle(hf); made = 1; }
    }
    if (!made) { show_bubble(S_FB_NEW_FAIL); return; }
    strncpy(g_lastNewPath, name, MAX_PATH - 1);
    g_lastNewPath[MAX_PATH - 1] = 0;
    sprintf(buf, "%s%s", name, S_FB_NEW_SUF);
    show_bubble(buf);
    dbg_log("quick: new file ok");
}

static void quick_launch(const char *target)
{
    int r;

    if (!target || !target[0]) { show_bubble(S_FB_APP_FAIL); return; }
    r = (int)(INT_PTR)ShellExecuteA(NULL, "open", target, NULL, NULL, SW_SHOWNORMAL);
    if (r <= 32) show_bubble(S_FB_APP_FAIL);
    else dbg_log("quick: launch ok");
}

/* ---------------- 自定义快捷: 独立的 apps.ini ----------------
   为什么不写进 deskpet.ini: config_save() 是整份重写(fopen "w"), 只写它认识的键,
   同文件里的自定义段会在下次换皮肤/缩放/拖动时被整段抹掉。所以单开一个文件。
   格式: 每行 "分类|显示名|启动目标"; 分类留空归"其他"; 也认两段写法 "显示名|启动目标"。
   目标可以是 exe 名(App Paths 解析) / 完整路径 / .lnk / 文件夹 / 文档 / 网址。

   分类的意义: 程序多了以后, 快捷页不再平铺一长条, 而是先列"办公 (3) ›"这类入口,
   点进去才是那个分类下的项 —— 菜单高度不随程序数量线性增长。 */

#define CUST_MAX 24
#define CUST_NAME_MAX 48
#define CUST_GRP_MAX 16
#define CUST_LINE_MAX 600

typedef struct {
    char grp[CUST_GRP_MAX];      /* 分类, UTF-8, 空 = 其他 */
    char label[CUST_NAME_MAX];   /* 显示名, UTF-8 */
    char target[MAX_PATH];       /* 启动目标 */
} CustApp;

typedef struct { char name[CUST_GRP_MAX]; int count; int first; } CustGroup;

static CustApp g_cust[CUST_MAX];
static int g_custCount = 0;
static char g_appsPath[MAX_PATH];
static CustGroup g_grp[CUST_MAX];
static int g_grpCount = 0;
static char g_grpLabels[CUST_MAX][40];
static MenuRow g_crows[CUST_MAX];
/* 新建项折叠成一行入口后的子页; 自定义项太多时折叠出来的「更多」子页 */
static int g_newCount = 0;
static MenuRow g_moreRows[CUST_MAX];
static int g_moreCount = 0;
static char g_moreLabel[40];
#define QUICK_FLAT_MAX 8        /* 自定义项平铺上限, 超过就折叠 */

/* tcc 没带 shellapi.h / shlobj.h: 用到的 Shell 函数与结构自己声明, 链接照样走 shell32 */
typedef struct {
    HICON hIcon;
    int iIcon;
    DWORD dwAttributes;
    char szDisplayName[MAX_PATH];
    char szTypeName[80];
} SHFILEINFOA;

#define SHGFI_ICON       0x00000100
#define SHGFI_LARGEICON  0x00000000

DWORD __stdcall SHGetFileInfoA(const char *path, DWORD attr, SHFILEINFOA *sfi, DWORD cb, DWORD flags);
/* tcc 的 gdiplus 头没带这个, 自己声明(库里有导出) */
int __stdcall GdipCreateBitmapFromHBITMAP(HBITMAP hbm, HBITMAP hbmMask, GpBitmap **bitmap);
int __stdcall GdipDrawImageI(GpGraphics *graphics, GpImage *image, int x, int y);
int __stdcall GdipDrawImageRectI(GpGraphics *graphics, GpImage *image, int x, int y, int width, int height);
void __stdcall DragAcceptFiles(HWND hwnd, int accept);
unsigned __stdcall DragQueryFileA(void *hdrop, unsigned idx, char *buf, unsigned cch);
void __stdcall DragFinish(void *hdrop);

/* 去掉首尾空白与成对引号 */
static void trim_target(char *s)
{
    int n;
    int i;

    n = lstrlenA(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = 0;
    while (s[0] == ' ' || s[0] == '\t') {
        for (i = 0; s[i]; i++) s[i] = s[i + 1];
    }
    n = lstrlenA(s);
    if (n >= 2 && s[0] == '"' && s[n - 1] == '"') {
        s[n - 1] = 0;
        for (i = 0; s[i]; i++) s[i] = s[i + 1];
    }
}

/* 同一目标是否已在列表里(不区分大小写) */
static int cust_find(const char *target)
{
    int i;

    for (i = 0; i < g_custCount; i++) {
        if (lstrcmpiA(g_cust[i].target, target) == 0) return i;
    }
    return -1;
}

static void apps_path_init(void)
{
    char dir[MAX_PATH];
    char *p;

    g_appsPath[0] = 0;
    if (!g_cfgPath[0]) return;
    if (g_diagMode) {                                /* 自检不碰用户的快捷列表 */
        lstrcpynA(g_appsPath, "diag-apps.ini", MAX_PATH);
        return;
    }
    lstrcpynA(dir, g_cfgPath, MAX_PATH);
    p = strrchr(dir, '\\');
    if (p) *p = 0;
    sprintf(g_appsPath, "%s\\apps.ini", dir);
}

static void apps_load(void)
{
    FILE *f;
    char line[CUST_LINE_MAX];
    char *p;
    char *sep1;
    char *sep2;
    int len;
    int n;

    g_custCount = 0;
    memset(g_cust, 0, sizeof(g_cust));
    if (!g_appsPath[0]) return;
    f = fopen(g_appsPath, "r");
    if (!f) return;
    n = 0;
    while (n < CUST_MAX && fgets(line, sizeof(line), f)) {
        p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!p[0] || p[0] == '#' || p[0] == '\r' || p[0] == '\n') continue;
        len = lstrlenA(p);
        while (len > 0 && (p[len - 1] == '\n' || p[len - 1] == '\r')) p[--len] = 0;
        sep1 = strchr(p, '|');
        if (!sep1) continue;
        *sep1 = 0;
        sep2 = strchr(sep1 + 1, '|');
        if (sep2) {
            *sep2 = 0;
            lstrcpynA(g_cust[n].grp, p, CUST_GRP_MAX);
            lstrcpynA(g_cust[n].label, sep1 + 1, CUST_NAME_MAX);
            lstrcpynA(g_cust[n].target, sep2 + 1, MAX_PATH);
        } else {
            g_cust[n].grp[0] = 0;
            lstrcpynA(g_cust[n].label, p, CUST_NAME_MAX);
            lstrcpynA(g_cust[n].target, sep1 + 1, MAX_PATH);
        }
        trim_target(g_cust[n].target);
        if (!g_cust[n].label[0] || !g_cust[n].target[0]) continue;
        if (cust_find(g_cust[n].target) >= 0) continue;   /* 同目标只留第一条 */
        n++;
    }
    fclose(f);
    g_custCount = n;
}

static void apps_save(void)
{
    FILE *f;
    int i;

    if (!g_appsPath[0]) return;
    f = fopen(g_appsPath, "w");
    if (!f) return;
    fprintf(f, "# 泽塔桌宠 · 自定义快捷\n");
    fprintf(f, "# 每行: 分类|显示名|启动目标      (分类留空 = 其他)\n");
    fprintf(f, "# 目标可以是 exe 名(如 code.exe)、完整路径、.lnk、文件夹、文档、网址\n");
    for (i = 0; i < g_custCount; i++) {
        fprintf(f, "%s|%s|%s\n", g_cust[i].grp, g_cust[i].label, g_cust[i].target);
    }
    fclose(f);
}

/* 加入一条(已存在就不重复加); grp 可为空 */
static int app_add(const char *label, const char *target, const char *grp)
{
    int idx;

    if (!label || !label[0] || !target || !target[0]) return 0;
    if (g_custCount >= CUST_MAX) return 0;
    idx = cust_find(target);
    if (idx >= 0) return 0;
    memset(&g_cust[g_custCount], 0, sizeof(CustApp));
    if (grp) lstrcpynA(g_cust[g_custCount].grp, grp, CUST_GRP_MAX);
    lstrcpynA(g_cust[g_custCount].label, label, CUST_NAME_MAX);
    lstrcpynA(g_cust[g_custCount].target, target, MAX_PATH);
    g_custCount++;
    apps_save();
    return 1;
}

static void cust_remove(int idx)
{
    int i;

    if (idx < 0 || idx >= g_custCount) return;
    for (i = idx; i + 1 < g_custCount; i++) g_cust[i] = g_cust[i + 1];
    g_custCount--;
    apps_save();
}

static void cust_swap(int a, int b)
{
    CustApp t;

    if (a < 0 || b < 0 || a >= g_custCount || b >= g_custCount || a == b) return;
    t = g_cust[a];
    g_cust[a] = g_cust[b];
    g_cust[b] = t;
    apps_save();
}

/* 分组: 按分类出现顺序聚合, 空分类归"其他"; 顺带把同类项排进 g_crows 并生成 "办公 (3)" */
static void grp_build(void)
{
    int i;
    int g;
    int k;
    int seg;
    const char *name;

    g_grpCount = 0;
    for (i = 0; i < g_custCount; i++) {
        name = g_cust[i].grp[0] ? g_cust[i].grp : S_GRP_OTHER;
        g = -1;
        for (k = 0; k < g_grpCount; k++) {
            if (lstrcmpiA(g_grp[k].name, name) == 0) { g = k; break; }
        }
        if (g < 0) {
            if (g_grpCount >= CUST_MAX) break;
            g = g_grpCount++;
            lstrcpynA(g_grp[g].name, name, CUST_GRP_MAX);
        }
    }
    seg = 0;
    for (k = 0; k < g_grpCount; k++) {
        g_grp[k].first = seg;
        g_grp[k].count = 0;
        for (i = 0; i < g_custCount; i++) {
            name = g_cust[i].grp[0] ? g_cust[i].grp : S_GRP_OTHER;
            if (lstrcmpiA(name, g_grp[k].name) != 0) continue;
            if (seg >= CUST_MAX) break;
            g_crows[seg].cmd = IDM_CUST_BASE + i;
            g_crows[seg].label = g_cust[i].label;
            seg++;
            g_grp[k].count++;
        }
        sprintf(g_grpLabels[k], "%s (%d)", g_grp[k].name, g_grp[k].count);
    }
}

/* 取目标的图标(16px). target 可以是完整路径, 也可以是 App Paths 里的 exe 名 */
static HICON icon_for_target(const char *target)
{
    char path[MAX_PATH];
    SHFILEINFOA sfi;
    HICON ico;

    path[0] = 0;
    if (strchr(target, '\\') || strchr(target, '/') || (target[0] && target[1] == ':')) {
        lstrcpynA(path, target, MAX_PATH);
    } else if (!app_path_get(target, path, MAX_PATH)) {
        lstrcpynA(path, target, MAX_PATH);
    }
    memset(&sfi, 0, sizeof(sfi));
    ico = NULL;
    /* 取 32px: 菜单在 150% DPI 下要把图标缩到 16 逻辑像素, 大图缩下去才不糊 */
    if (SHGetFileInfoA(path, 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON)) ico = sfi.hIcon;
    if (!ico) {
        /* 只写 notepad.exe 这种名字时 App Paths 查不到, 再按常见系统目录找:
           System32(ss 自带 exe)、%SystemRoot%(explorer/regedit)、WindowsPowerShell\v1.0(powershell) */
        char sys[MAX_PATH];
        char win[MAX_PATH];
        char cand[MAX_PATH];

        sys[0] = 0;
        win[0] = 0;
        GetSystemDirectoryA(sys, MAX_PATH);
        GetWindowsDirectoryA(win, MAX_PATH);
        if (sys[0]) {
            sprintf(cand, "%s\\%s", sys, target);
            if (SHGetFileInfoA(cand, 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON)) ico = sfi.hIcon;
        }
        if (!ico && win[0]) {
            sprintf(cand, "%s\\%s", win, target);
            if (SHGetFileInfoA(cand, 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON)) ico = sfi.hIcon;
        }
        if (!ico && sys[0]) {
            sprintf(cand, "%s\\WindowsPowerShell\\v1.0\\%s", sys, target);
            if (SHGetFileInfoA(cand, 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON)) ico = sfi.hIcon;
        }
    }
    return ico;
}

/* key -> HICON 缓存: 菜单每次重绘都调 SHGetFileInfo 会拖慢(每个 5-15ms) */
#define ICO_CACHE_MAX 32
static HICON g_icoC[ICO_CACHE_MAX];
static char g_icoK[ICO_CACHE_MAX][MAX_PATH];
static int g_icoN = 0;

static HICON icon_cached(const char *target)
{
    int i;

    if (!target || !target[0]) return NULL;
    for (i = 0; i < g_icoN; i++) {
        if (lstrcmpiA(g_icoK[i], target) == 0) return g_icoC[i];
    }
    if (g_icoN >= ICO_CACHE_MAX) return NULL;      /* 满了就不再取, 保住响应速度 */
    lstrcpynA(g_icoK[g_icoN], target, MAX_PATH);
    g_icoC[g_icoN] = icon_for_target(target);
    g_icoN++;
    return g_icoC[g_icoN - 1];
}

/* HICON -> GpBitmap(32bpp ARGB).
   直接 GdipCreateBitmapFromHBITMAP 只认 1bpp mask, 老式图标(Everything/heidisql 这类)
   会留下整块黑底; 所以自己取 color 位图 + mask 位图, 逐像素把 mask 当 alpha 合成.
   32bpp 图标本身带 alpha 时优先用它, mask 只在没有 alpha 的图标上生效. */
static GpBitmap *bmp_from_icon(HICON ico)
{
    ICONINFO ii;
    GpBitmap *bmp;
    BITMAP bm;
    BITMAPINFO bmi;
    HDC sdc;
    BYTE *cbuf;
    BYTE *mbuf;
    BYTE *argb;
    int w;
    int h;
    int ms;
    int x;
    int y;
    int hasA;
    int i;

    bmp = NULL;
    cbuf = NULL;
    mbuf = NULL;
    argb = NULL;
    sdc = NULL;
    if (!ico) return NULL;
    memset(&ii, 0, sizeof(ii));
    if (!GetIconInfo(ico, &ii)) return NULL;
    memset(&bm, 0, sizeof(bm));
    if (!ii.hbmColor || !GetObject(ii.hbmColor, sizeof(bm), &bm)) goto done;
    w = bm.bmWidth;
    h = bm.bmHeight;
    if (w <= 0 || h <= 0 || w > 256 || h > 256) goto done;
    sdc = CreateCompatibleDC(NULL);
    if (!sdc) goto done;
    cbuf = (BYTE *)HeapAlloc(GetProcessHeap(), 0, (size_t)w * h * 4);
    if (!cbuf) goto done;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;              /* 负高 = top-down, 和后面按行处理一致 */
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    GetDIBits(sdc, ii.hbmColor, 0, h, cbuf, &bmi, DIB_RGB_COLORS);

    ms = ((w + 31) / 32) * 4;
    if (ii.hbmMask) {
        mbuf = (BYTE *)HeapAlloc(GetProcessHeap(), 0, (size_t)ms * h);
        if (mbuf) {
            memset(&bmi, 0, sizeof(bmi));
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = w;
            bmi.bmiHeader.biHeight = -h;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 1;
            bmi.bmiHeader.biCompression = BI_RGB;
            GetDIBits(sdc, ii.hbmMask, 0, h, mbuf, &bmi, DIB_RGB_COLORS);
        }
    }

    hasA = 0;
    for (i = 0; i < w * h; i++) {
        if (cbuf[i * 4 + 3]) { hasA = 1; break; }
    }
    argb = (BYTE *)HeapAlloc(GetProcessHeap(), 0, (size_t)w * h * 4);
    if (!argb) goto done;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            BYTE *c = cbuf + ((size_t)y * w + x) * 4;
            BYTE *d = argb + ((size_t)y * w + x) * 4;
            int a;

            if (hasA) a = c[3];
            else if (mbuf) a = (mbuf[y * ms + (x >> 3)] & (0x80 >> (x & 7))) ? 0 : 255;
            else a = 255;
            d[0] = c[0];
            d[1] = c[1];
            d[2] = c[2];
            d[3] = (BYTE)a;
        }
    }
    GdipCreateBitmapFromScan0(w, h, w * 4, GP_PIXELFORMAT_32BPP_ARGB, argb, &bmp);

done:
    if (argb) HeapFree(GetProcessHeap(), 0, argb);
    if (mbuf) HeapFree(GetProcessHeap(), 0, mbuf);
    if (cbuf) HeapFree(GetProcessHeap(), 0, cbuf);
    if (sdc) DeleteDC(sdc);
    if (ii.hbmColor) DeleteObject(ii.hbmColor);
    if (ii.hbmMask) DeleteObject(ii.hbmMask);
    return bmp;
}

/* 菜单某一行该显示哪个图标: 自定义项看 target, 自动探测的软件看该行真实路径 */
static HICON row_icon_at(int i, int cmd)
{
    int idx;

    if (cmd >= IDM_CUST_BASE && cmd < IDM_CUST_BASE + CUST_MAX) {
        idx = cmd - IDM_CUST_BASE;
        if (idx >= 0 && idx < g_custCount) return icon_cached(g_cust[idx].target);
        return NULL;
    }
    if (cmd >= IDM_APP_BASE && cmd < IDM_APP_BASE + 16) {
        if (i >= 0 && i < g_qcount) return icon_cached(g_qlaunch[i]);
    }
    return NULL;
}

/* 拖进来的一批文件全加进去; 返回加了几条, last 回传最后一条显示名(给气泡用) */
static int drop_add_files(void *hdrop, char *lastName, int lastCap)
{
    char path[MAX_PATH];
    char label[CUST_NAME_MAX];
    char *base;
    char *dot;
    int n;
    int i;
    int added;

    added = 0;
    if (lastName && lastCap > 0) lastName[0] = 0;
    n = (int)DragQueryFileA(hdrop, 0xFFFFFFFFu, NULL, 0);
    for (i = 0; i < n; i++) {
        path[0] = 0;
        if (!DragQueryFileA(hdrop, (unsigned)i, path, MAX_PATH) || !path[0]) continue;
        base = (char *)path_base(path);
        lstrcpynA(label, base, CUST_NAME_MAX);
        dot = strrchr(label, '.');
        if (dot && dot != label) *dot = 0;                 /* 去掉扩展名当显示名 */
        if (app_add(label, path, NULL)) {
            added++;
            if (lastName && lastCap > 0) lstrcpynA(lastName, label, lastCap);
        }
    }
    return added;
}

/* 现算一遍"快捷"页: 只排真能用的; 新建与软件之间一条分隔; 记事本兜底 */
static void quick_build(void)
{
    int i;
    int n;
    int na;
    int k;
    int j;
    char mode;
    char used[QUICK_MAX][64];
    char label[96];
    char path[MAX_PATH];

    n = 0;
    na = 0;
    g_qnew = 0;
    g_qapp = 0;
    grp_build();

    /* 1) 新建常用文件: 快捷页不再列这项(直接用资源管理器右键新建更快)。
          这里仍统计"本机能建几种", 供 --diag/--quicktest 取证用 */
    g_newCount = 0;
    for (i = 0; i < NEW_DEF_COUNT; i++) {
        if (!new_capable(i, &mode)) continue;
        g_newCount++;
    }
    g_qnew = g_newCount;

    /* 2) 自定义项: 分类 >= 2 个时先列分类入口(点进去才是那个分类的项), 否则直接平铺 */
    if (g_custCount > 0) {
        if (n > 0 && n < QUICK_MAX - 1) {
            g_qrows[n].cmd = 0;
            g_qrows[n].label = "";
            n++;
        }
        if (g_grpCount >= 2) {
            for (k = 0; k < g_grpCount && n < QUICK_MAX - 1; k++) {
                g_qrows[n].cmd = IDM_GRP_CUST_BASE + k;
                g_qrows[n].label = g_grpLabels[k];
                n++;
            }
        } else {
            int shown;

            shown = g_custCount > QUICK_FLAT_MAX ? QUICK_FLAT_MAX : g_custCount;
            for (k = 0; k < shown && n < QUICK_MAX - 2; k++) {
                g_qrows[n].cmd = IDM_CUST_BASE + k;
                g_qrows[n].label = g_cust[k].label;
                n++;
            }
            g_moreCount = 0;
            if (g_custCount > shown) {
                for (k = shown; k < g_custCount; k++) {
                    g_moreRows[g_moreCount].cmd = IDM_CUST_BASE + k;
                    g_moreRows[g_moreCount].label = g_cust[k].label;
                    g_moreCount++;
                }
                sprintf(g_moreLabel, "%s (%d)", S_MENU_MORE, g_moreCount);
                g_qrows[n].cmd = IDM_GROUP_MORE;
                g_qrows[n].label = g_moreLabel;
                n++;
            }
        }
    } else {
        g_moreCount = 0;
    }

    /* 3) 自动探测的软件: 按真实目标去重(WPS 会占住 winword.exe 这个名),
          自定义里已经有的程序也不再重复列一遍 */
    for (i = 0; i < APP_DEF_COUNT && n < QUICK_MAX - 1; i++) {
        const char *base;
        int dup;
        int cidx;

        if (!app_path_get(APP_DEFS[i].exe, path, MAX_PATH)) continue;
        base = path_base(path);
        dup = 0;
        for (j = 0; j < na; j++) {
            if (strcmp(used[j], base) == 0) { dup = 1; break; }
        }
        if (dup) continue;
        cidx = -1;
        for (j = 0; j < g_custCount; j++) {
            if (name_eq(path_base(g_cust[j].target), base)) { cidx = j; break; }
        }
        if (cidx >= 0) continue;
        strncpy(used[na], base, 63);
        used[na][63] = 0;
        /* 显示名按真实目标文件名定: 指向 wps.exe 就别写 Word */
        if (name_eq(base, "wpp.exe")) strcpy(label, S_APP_WPP);
        else if (name_eq(base, "wps.exe")) strcpy(label, S_APP_WPS);
        else if (name_eq(base, "et.exe")) strcpy(label, S_APP_ET);
        else if (name_eq(base, "winword.exe")) strcpy(label, S_APP_WORD);
        else if (name_eq(base, "excel.exe")) strcpy(label, S_APP_EXCEL);
        else if (name_eq(base, "powerpnt.exe")) strcpy(label, S_APP_PPT);
        else sprintf(label, "%s %s", S_APP_FALLBACK, base);
        if (n > 0 && na == 0 && g_qrows[n - 1].cmd != 0 && n + 1 < QUICK_MAX) {
            g_qrows[n].cmd = 0;
            g_qrows[n].label = "";
            n++;
        }
        strncpy(g_qlabels[n], label, 63);
        g_qlabels[n][63] = 0;
        strncpy(g_qlaunch[n], path, MAX_PATH - 1);
        g_qlaunch[n][MAX_PATH - 1] = 0;
        g_qrows[n].cmd = APP_DEFS[i].cmd;
        g_qrows[n].label = g_qlabels[n];
        n++;
        na++;
        g_qapp++;
    }

    /* 4) 记事本永远兜底, 快捷页不会空 */
    if (n < QUICK_MAX) {
        strcpy(g_qlabels[n], S_APP_NOTE);
        strcpy(g_qlaunch[n], "notepad.exe");
        g_qrows[n].cmd = IDM_APP_BASE + 9;
        g_qrows[n].label = g_qlabels[n];
        n++;
        g_qapp++;
    }
    /* 5) 管理入口放最后 */
    if (n < QUICK_MAX) {
        g_qrows[n].cmd = IDM_MANAGE;
        g_qrows[n].label = S_MENU_MANAGE;
        n++;
    }
    g_qcount = n;
}

static void quick_run(int cmd)
{
    int i;

    if (cmd >= IDM_CUST_BASE && cmd < IDM_CUST_BASE + CUST_MAX) {
        i = cmd - IDM_CUST_BASE;
        if (i >= 0 && i < g_custCount) quick_launch(g_cust[i].target);
        return;
    }
    for (i = 0; i < NEW_DEF_COUNT; i++) {
        if (cmd == NEW_DEFS[i].cmd) {
            quick_new_file(i);
            return;
        }
    }
    for (i = 0; i < g_qcount; i++) {
        if (g_qrows[i].cmd == cmd) {
            quick_launch(g_qlaunch[i]);
            return;
        }
    }
}

static int g_menuPage = MENU_PAGE_MAIN;   /* 子列当前页; MENU_PAGE_MAIN = 没有子列 */
static int g_subSide = 0;                 /* 0 = 子列在右, 1 = 子列在左 */
static int g_subLand = 0;                 /* 本次会话是否已经定过方向 */
static int g_subPending = MENU_PAGE_MAIN; /* 计时器里等着展开的页 */
static int g_hoverCol = 0;                /* 0 = 主列, 1 = 子列 */
static int g_anchorX = 0;                 /* 主列左上角锚点: 子列展开时主列不动 */
static int g_anchorY = 0;

/* 皮肤名: 菜单显示 + 换皮肤后气泡提示 */
static const char *const SKIN_NAMES[] = { S_SKIN1, S_SKIN2, S_SKIN3, S_SKIN4 };

/* 直接选一套外观: 立即重绘 + 落盘 + 冒名字气泡. 菜单不关, 方便连着对比 */
static void skin_pick(int idx)
{
    if (idx < 0 || idx >= SKIN_COUNT) return;
    g_skin = idx;
    render_scene(now_sec());
    present();
    config_save();
    show_bubble(SKIN_NAMES[idx]);
    dbg_log("skin: picked");
}

/* 自检用的扩展命令回调 */
static void ext_test_run(void)
{
}

static int g_menuHover = -1;      /* 高亮行号(列内) */
static int g_menuX = 0;           /* 窗口左上角 */
static int g_menuY = 0;
static int g_menuClassReady = 0;

static void reminder_panel_open(void);
static void quick_panel_open(void);
static void note_open(void);
static void game_open(int kind);

/* 一行文案: 组的入口带箭头, 久坐行跟档位走, 定时提醒行显示条数 */
static int page_of_group(int cmd);

static const char *label_for(int cmd, const char *raw)
{
    static char buf[96];

    if (cmd == IDM_REST) {
        if (!g_restOn) sprintf(buf, "%s %s", raw, S_REST_OFF_TAG);
        else sprintf(buf, "%s %d%s", raw, REST_MINUTES[g_restMinIdx], S_REST_MIN_TAG);
        return buf;
    }
    if (cmd == IDM_TIMER && g_remCount > 0) {
        sprintf(buf, "%s %d", raw, g_remCount);
        return buf;
    }
    /* 有下一级的项统一挂箭头: 直接问 page_of_group, 以后加分组不用再改这里 */
    if (cmd && page_of_group(cmd) != MENU_PAGE_MAIN) {
        sprintf(buf, "%s%s", raw, S_MENU_ARROW);
        return buf;
    }
    return raw;
}

static int page_of_group(int cmd)
{
    if (cmd == IDM_GROUP_MORE) return MENU_PAGE_MORE;
    if (cmd >= IDM_GRP_CUST_BASE && cmd < IDM_GRP_CUST_BASE + CUST_MAX) {
        return MENU_PAGE_CUST0 + (cmd - IDM_GRP_CUST_BASE);
    }
    switch (cmd) {
    case IDM_GROUP_ACT: return MENU_PAGE_ACT;
    case IDM_GROUP_LOOK: return MENU_PAGE_LOOK;
    case IDM_GROUP_REMIND: return MENU_PAGE_REMIND;
    case IDM_GROUP_SET: return MENU_PAGE_SET;
    case IDM_GROUP_QUICK: return MENU_PAGE_QUICK;
    case IDM_GROUP_GAME: return MENU_PAGE_GAME;
    default: return MENU_PAGE_MAIN;
    }
}

/* ---- 主列 ---- */
static int main_rows(void)
{
    int n;

    n = (int)(sizeof(M_MAIN) / sizeof(M_MAIN[0]));
    if (g_extCount > 0) n += 1 + g_extCount;   /* 末尾挂扩展项: 一条分隔 + 每项一行 */
    return n;
}

static int main_cmd_at(int i)
{
    int base;

    base = (int)(sizeof(M_MAIN) / sizeof(M_MAIN[0]));
    if (i < base) return M_MAIN[i].cmd;
    if (i == base) return 0;
    i -= base + 1;
    if (i >= 0 && i < g_extCount) return g_extCmds[i].id;
    return 0;
}

static const char *main_label_at(int i)
{
    int base;
    int k;

    base = (int)(sizeof(M_MAIN) / sizeof(M_MAIN[0]));
    if (i >= base) {
        k = i - base - 1;
        if (k >= 0 && k < g_extCount) return g_extCmds[k].label;
        return "";
    }
    return label_for(M_MAIN[i].cmd, M_MAIN[i].label);
}

/* ---- 子列: 当前页去掉"返回上级"和它前面那条分隔 ---- */
static int cust_page_of(int page)      /* 分类子页 -> 分类序号, 不是则 -1 */
{
    if (page < MENU_PAGE_CUST0 || page >= MENU_PAGE_CUST0 + g_grpCount) return -1;
    return page - MENU_PAGE_CUST0;
}

static const MenuRow *page_row_at(int i)
{
    int g;

    if (g_menuPage == MENU_PAGE_MORE) {
        if (i < 0 || i >= g_moreCount) return NULL;
        return &g_moreRows[i];
    }
    g = cust_page_of(g_menuPage);
    if (g >= 0) {
        if (i < 0 || i >= g_grp[g].count) return NULL;
        return &g_crows[g_grp[g].first + i];
    }
    switch (g_menuPage) {
    case MENU_PAGE_ACT: return &M_ACT[i];
    case MENU_PAGE_LOOK: return &M_LOOK[i];
    case MENU_PAGE_REMIND: return &M_REMIND[i];
    case MENU_PAGE_SET: return &M_SET[i];
    case MENU_PAGE_QUICK: return &g_qrows[i];
    case MENU_PAGE_GAME: return &M_GAME[i];
    default: return NULL;
    }
}

static int page_raw_rows(void)
{
    int g;

    if (g_menuPage == MENU_PAGE_MORE) return g_moreCount;
    g = cust_page_of(g_menuPage);
    if (g >= 0) return g_grp[g].count;
    switch (g_menuPage) {
    case MENU_PAGE_ACT: return (int)(sizeof(M_ACT) / sizeof(M_ACT[0]));
    case MENU_PAGE_LOOK: return (int)(sizeof(M_LOOK) / sizeof(M_LOOK[0]));
    case MENU_PAGE_REMIND: return (int)(sizeof(M_REMIND) / sizeof(M_REMIND[0]));
    case MENU_PAGE_SET: return (int)(sizeof(M_SET) / sizeof(M_SET[0]));
    case MENU_PAGE_QUICK: return g_qcount;
    case MENU_PAGE_GAME: return (int)(sizeof(M_GAME) / sizeof(M_GAME[0]));
    default: return 0;
    }
}

static int sub_rows(void)
{
    int n;

    n = page_raw_rows();
    while (n > 0) {
        int cmd = page_row_at(n - 1)->cmd;
        if (cmd == IDM_BACK || cmd == 0) n--;    /* 末尾的返回行 + 分隔线都不要 */
        else break;
    }
    return n;
}

static int sub_cmd_at(int i)
{
    return page_row_at(i)->cmd;
}

static const char *sub_label_at(int i)
{
    const MenuRow *row;

    row = page_row_at(i);
    return label_for(row->cmd, row->label);
}

/* ---- 两列的公共几何 ---- */
static int sub_shown(void)
{
    return (g_menuPage != MENU_PAGE_MAIN) && sub_rows() > 0;
}

static int col_rows_at(int coln)
{
    return (coln == 0) ? main_rows() : sub_rows();
}

static int col_cmd_at(int coln, int i)
{
    return (coln == 0) ? main_cmd_at(i) : sub_cmd_at(i);
}

static const char *col_label_at(int coln, int i)
{
    return (coln == 0) ? main_label_at(i) : sub_label_at(i);
}

/* 列左上角在窗口里的逻辑 x */
static float col_x(int coln)
{
    float leftX;
    float rightX;

    if (!sub_shown()) return 0.0f;
    leftX = 0.0f;
    if (g_subSide == 0) {
        if (coln == 0) return leftX;
        return (float)(MENU_W + MENU_SUB_GAP);
    }
    rightX = (float)(MENU_W + MENU_SUB_GAP);
    if (coln == 0) return rightX;
    return leftX;
}

static float col_height(int coln);

/* 列在窗口里的顶部 y。子列比主列长时返回负数: 子列底边钉在主列底边, 多出来的向上长,
   这样主菜单不会被撑长(窗口 y 由 menu_relayout 一起上移, 主列在屏幕上位置不变). */
static float col_y0(int coln)
{
    float h0;
    float h1;

    if (!sub_shown()) return 0.0f;
    h0 = col_height(0);
    h1 = col_height(1);
    if (h1 <= h0) return 0.0f;              /* 子列不比主列长: 两列顶对齐, 保持老行为 */
    if (coln == 1) return 0.0f;             /* 子列占满整高 */
    return h1 - h0;                         /* 主列下移, 底边与子列底边对齐 */
}

static float col_height(int coln)
{
    int i;
    int n;
    float h;

    h = (float)(MENU_PAD * 2);
    n = col_rows_at(coln);
    for (i = 0; i < n; i++) h += (col_cmd_at(coln, i) == 0) ? (float)MENU_SEP_H : (float)MENU_ROW_H;
    return h;
}

static float col_row_y(int coln, int index)
{
    int i;
    float y;

    y = col_y0(coln) + (float)MENU_PAD;
    for (i = 0; i < index; i++) y += (col_cmd_at(coln, i) == 0) ? (float)MENU_SEP_H : (float)MENU_ROW_H;
    return y;
}

/* 命中: 返回列内行号, colOut 给出列号; 落在两列之间的缝里返回 -1 */
static int menu_hit(float lx, float ly, int *colOut)
{
    int coln;
    int i;
    int n;
    float y;

    *colOut = 0;
    if (sub_shown()) {
        float subX = col_x(1);
        float mainX = col_x(0);
        if (lx >= subX && lx < subX + (float)MENU_W) coln = 1;
        else if (lx >= mainX && lx < mainX + (float)MENU_W) coln = 0;
        else return -1;                       /* 缝隙: 不算命中, 也不收起子列 */
    } else {
        if (lx < 0.0f || lx >= (float)MENU_W) return -1;
        coln = 0;
    }
    *colOut = coln;
    n = col_rows_at(coln);
    y = col_y0(coln) + (float)MENU_PAD;
    for (i = 0; i < n; i++) {
        if (col_cmd_at(coln, i) == 0) {
            y += (float)MENU_SEP_H;
            continue;
        }
        if (ly >= y && ly < y + (float)MENU_ROW_H) return i;
        y += (float)MENU_ROW_H;
    }
    return -1;
}

/* ---- 兼容入口: 老代码/自检按"只有主列"的方式调用 ---- */
static int menu_rows(void)
{
    return main_rows();
}

static float menu_height(void)
{
    return col_height(0);
}

static void run_menu_command(int cmd)
{
    int i;
    char fbuf[64];

    if (cmd >= IDM_SKIN_BASE && cmd < IDM_SKIN_BASE + SKIN_COUNT) {
        skin_pick(cmd - IDM_SKIN_BASE);
        return;
    }

    if (cmd >= IDM_CUST_BASE && cmd < IDM_CUST_BASE + CUST_MAX) {
        quick_run(cmd);
        return;
    }
    if (cmd == IDM_MANAGE) {
        quick_panel_open();
        return;
    }

    if ((cmd >= IDM_NEW_BASE && cmd < IDM_NEW_BASE + 8) ||
        (cmd >= IDM_APP_BASE && cmd < IDM_APP_BASE + 16)) {
        quick_run(cmd);
        return;
    }

    if (cmd >= IDM_GAME_BASE && cmd < IDM_GAME_BASE + 11) {   /* 11 = GAME_COUNT */
        game_open(cmd - IDM_GAME_BASE + 1);
        return;
    }

    if (cmd >= IDM_EXT_BASE) {        for (i = 0; i < g_extCount; i++) {
            if (g_extCmds[i].id == cmd) {
                g_extHits++;
                g_extCmds[i].run();
                break;
            }
        }
        return;
    }

    switch (cmd) {
    case IDM_CHARGE: start_interaction(1, FB_CHARGE); break;
    case IDM_POLISH: start_interaction(2, FB_POLISH); break;
    case IDM_CALIBRATE: start_interaction(3, FB_CALIBRATE); break;
    case IDM_SCAN: start_interaction(4, FB_SCAN); break;
    case IDM_BIGGER: apply_scale_delta(0.1f); break;
    case IDM_SMALLER: apply_scale_delta(-0.1f); break;
    case IDM_REST:
        /* 关 -> 开(保留档位) / 30->45->60->90->关 */
        if (g_restOn) {
            if (g_restMinIdx + 1 >= REST_MIN_COUNT) {
                g_restOn = 0;
                g_restMinIdx = 1;
            } else {
                g_restMinIdx++;
            }
        } else {
            g_restOn = 1;
        }
        g_restPeriod = (double)REST_MINUTES[g_restMinIdx] * 60.0;
        g_nextRest = now_sec() + g_restPeriod;
        if (g_restOn) {
            sprintf(fbuf, "%s%d%s", S_FB_REST_EVERY_PRE, REST_MINUTES[g_restMinIdx], S_FB_REST_EVERY_POST);
            show_bubble(fbuf);
        } else {
            show_bubble(S_FB_REST_OFF);
        }
        render_scene(now_sec());
        present();
        config_save();
        break;
    case IDM_AUTORUN:
        autorun_set(!autorun_get());
        show_bubble(autorun_get() ? S_FB_AUTORUN_ON : S_FB_AUTORUN_OFF);
        render_scene(now_sec());
        present();
        break;
    case IDM_HIDE: ShowWindow(g_hwnd, SW_HIDE); break;
    case IDM_TIMER: reminder_panel_open(); break;
    case IDM_NOTE: note_open(); break;
    case IDM_ABOUT:
        MessageBoxW(g_hwnd, wide(S_ABOUT_BODY), wide2(S_ABOUT_TITLE), MB_OK | MB_ICONINFORMATION);
        break;
    case IDM_QUIT: DestroyWindow(g_hwnd); break;
    default: break;
    }
}

static void draw_menu_text(GpGraphics *g, const char *utf8, float x, float y, float w, float h)
{
    WCHAR tmp[160];
    int n;

    n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, tmp, 159);
    if (n <= 0) return;
    text_at(g, tmp, n - 1, x, y, w, h, g_menuScale);
}

static void draw_check(GpGraphics *g, float x, float y)
{
    line_stroke(g, penCheck, x, y + 6.0f, x + 5.0f, y + 11.0f);
    line_stroke(g, penCheck, x + 5.0f, y + 11.0f, x + 13.0f, y + 1.0f);
}

/* 两列各画一张卡片; GDI+ 的 float 实参一律先算成局部变量(表达式实参在 tcc x64 下会画歪) */
static void menu_paint(void)
{
    int coln;
    int last;
    int i;
    int n;
    int cmd;
    float ox;
    float h;
    float y;
    float r;
    float px;
    float py;
    float pw;
    float ph;
    float hx0;
    float hy0;
    float hw;
    float hh;
    float lx1;
    float ly1;
    float lx2;
    float ly2;
    float tx;
    float ty;
    float tw;
    float th;
    float cx;
    float cy;
    int colIcon;

    if (!g_menuSfc.g) return;
    GdipResetWorldTransform(g_menuSfc.g);
    GdipSetCompositingMode(g_menuSfc.g, GP_COMPOSITING_SOURCE_COPY);
    GdipGraphicsClear(g_menuSfc.g, 0x00000000);
    GdipSetCompositingMode(g_menuSfc.g, 0);
    GdipSetSmoothingMode(g_menuSfc.g, GP_SMOOTHING_ANTIALIAS);
    GdipSetPixelOffsetMode(g_menuSfc.g, GP_PIXEL_OFFSET_HIGH_QUALITY);
    GdipScaleWorldTransform(g_menuSfc.g, g_menuScale, g_menuScale, GP_MATRIX_APPEND);

    last = sub_shown() ? 1 : 0;
    pw = (float)MENU_W - 1.0f;
    r = 12.0f;
    for (coln = 0; coln <= last; coln++) {
        ox = col_x(coln);
        h = col_height(coln);

        px = ox + 0.5f;
        py = col_y0(coln) + 0.5f;
        ph = h - 1.0f;
        round_rect(g_menuSfc.g, bMenuBg, px, py, pw, ph, r);
        round_stroke(g_menuSfc.g, penMenuEdge, px, py, pw, ph, r);

        if (g_menuHover >= 0 && g_hoverCol == coln && col_cmd_at(coln, g_menuHover) != 0) {
            y = col_row_y(coln, g_menuHover);
            hx0 = ox + 8.0f;
            hy0 = y + 2.0f;
            hw = pw - 15.0f;
            hh = (float)MENU_ROW_H - 4.0f;
            round_rect(g_menuSfc.g, bMenuHi, hx0, hy0, hw, hh, 8.0f);
        }

        GdipSetSolidFillColor(bText, 0xFF16233A);
        colIcon = (coln == 1) &&
                  (g_menuPage == MENU_PAGE_QUICK || cust_page_of(g_menuPage) >= 0);
        n = col_rows_at(coln);
        for (i = 0; i < n; i++) {
            cmd = col_cmd_at(coln, i);
            y = col_row_y(coln, i);
            if (cmd == 0) {
                lx1 = ox + 14.0f;
                ly1 = y + 4.0f;
                lx2 = ox + (float)MENU_W - 14.0f;
                ly2 = ly1;
                line_stroke(g_menuSfc.g, penMenuLine, lx1, ly1, lx2, ly2);
                continue;
            }
            tx = ox + (colIcon ? 41.0f : 18.0f);
            ty = y + 8.0f;
            tw = (float)MENU_W - (colIcon ? 53.0f : 30.0f);
            th = (float)MENU_ROW_H - 10.0f;
            if (colIcon) {
                HICON ico = row_icon_at(i, cmd);
                GpBitmap *ib = bmp_from_icon(ico);
                if (ib) {
                    GdipDrawImageRectI(g_menuSfc.g, (GpImage *)ib,
                                       (int)(ox + 16.0f), (int)(y + 8.0f), 16, 16);
                    GdipDisposeImage((GpImage *)ib);
                }
            }
            draw_menu_text(g_menuSfc.g, col_label_at(coln, i), tx, ty, tw, th);
            if ((cmd == IDM_REST && g_restOn) || (cmd == IDM_AUTORUN && autorun_get()) ||
                (cmd >= IDM_SKIN_BASE && cmd < IDM_SKIN_BASE + SKIN_COUNT &&
                 (cmd - IDM_SKIN_BASE) == g_skin)) {
                cx = ox + (float)MENU_W - 24.0f;
                cy = y + 9.0f;
                draw_check(g_menuSfc.g, cx, cy);
            }
        }
    }
    surface_lock(&g_menuSfc);
}

static void menu_present(void)
{
    if (!g_menuWnd || !g_menuSfc.dc) return;
    present_surface(g_menuWnd, &g_menuSfc, g_menuX, g_menuY);
}

/* 重建菜单表面: 先建新的, 成功才替换释放旧的, 失败保留旧表面（不空窗） */
static int menu_rebuild_surface(int w, int h)
{
    Surface tmp;
    Surface old;

    if (!surface_create(&tmp, w, h)) return 0;
    old = g_menuSfc;
    g_menuSfc = tmp;
    surface_free(&old);
    return 1;
}

static int menu_win_w(void)
{
    int cw;

    cw = sub_shown() ? (MENU_W * 2 + MENU_SUB_GAP) : MENU_W;
    return (int)((float)cw * g_menuScale + 0.5f);
}

static int menu_win_h(void)
{
    float h;
    float sh;

    h = col_height(0);
    if (sub_shown()) {
        sh = col_height(1);
        if (sh > h) h = sh;
    }
    return (int)(h * g_menuScale + 0.5f);
}

/* 重排窗口: 主列钉在原锚点不动, 子列往哪边长由 g_subSide 决定, 最后夹进工作区 */
static void menu_relayout(void)
{
    int w;
    int h;
    int x;
    int y;
    int dw;
    int vx;
    int vy;
    int vw;
    int vh;

    if (!g_menuWnd) return;
    w = menu_win_w();
    h = menu_win_h();
    dw = (int)((float)(MENU_W + MENU_SUB_GAP) * g_menuScale + 0.5f);
    if (!work_rect_at(g_anchorX, g_anchorY, &vx, &vy, &vw, &vh)) get_virtual_rect(&vx, &vy, &vw, &vh);

    x = g_anchorX;
    if (sub_shown() && g_subSide == 1) x = g_anchorX - dw;
    if (x + w > vx + vw) x = vx + vw - w;
    if (x < vx) x = vx;
    /* 子列更长时窗口整体上移(col_y0(0) 是主列在窗口内下移的量), 主列在屏幕上位置不变 */
    y = g_anchorY - (int)(col_y0(0) * g_menuScale + 0.5f);
    if (y + h > vy + vh) y = vy + vh - h;
    if (y < vy) y = vy;

    g_menuX = x;
    g_menuY = y;
    /* 不在这里 SetWindowPos: 那会让窗口先按新尺寸显示旧内容(一帧拉伸/裁切的旧图 = 闪烁)。
       UpdateLayeredWindow(pptDst + psize) 会把位置、尺寸、像素一起提交, 只有一次上屏。 */
    if (!menu_rebuild_surface(w, h)) {
        dbg_log("menu: surface failed on relayout");
        return;
    }
    menu_paint();
    menu_present();
}

/* 开关子列; 方向只在第一次展开时定一次 */
static void menu_set_sub(int page)
{
    int wR;
    int vx;
    int vy;
    int vw;
    int vh;

    if (!g_menuWnd) return;
    if (page == MENU_PAGE_MAIN) {
        if (!sub_shown()) return;
        g_menuPage = MENU_PAGE_MAIN;
        g_hoverCol = 0;
        g_subLand = 0;
        g_subSide = 0;
        menu_relayout();
        return;
    }
    if (!g_subLand) {
        if (!work_rect_at(g_anchorX, g_anchorY, &vx, &vy, &vw, &vh)) get_virtual_rect(&vx, &vy, &vw, &vh);
        wR = g_anchorX + (int)((float)(MENU_W * 2 + MENU_SUB_GAP) * g_menuScale + 0.5f);
        g_subSide = (wR <= vx + vw) ? 0 : 1;
        g_subLand = 1;
    }
    g_menuPage = page;
    menu_relayout();
}

static void menu_set_page(int page)
{
    menu_set_sub(page);
}

/* hover 决策: 一级组 -> 起 320ms 计时器; 子列里 -> 取消计时器; 普通项 -> 收起子列 */
static void menu_hover_update(void)
{
    int cmd;
    int page;

    if (g_menuHover < 0) {
        KillTimer(g_menuWnd, MENU_TIMER_SUB);   /* 缝隙/空白不收起, 给跨缝留时间 */
        return;
    }
    if (g_hoverCol == 1) {
        KillTimer(g_menuWnd, MENU_TIMER_SUB);
        return;
    }
    cmd = col_cmd_at(0, g_menuHover);
    page = page_of_group(cmd);
    if (page != MENU_PAGE_MAIN) {
        if (g_menuPage != page) {
            g_subPending = page;
            SetTimer(g_menuWnd, MENU_TIMER_SUB, MENU_SUB_DELAY, NULL);
        }
        return;
    }
    if (sub_shown()) {
        g_subPending = MENU_PAGE_MAIN;
        menu_set_sub(MENU_PAGE_MAIN);           /* 像原生菜单那样, 移到普通项就收起子列 */
        return;
    }
    KillTimer(g_menuWnd, MENU_TIMER_SUB);
}

static void menu_close(void)
{
    if (!g_menuWnd) return;
    KillTimer(g_menuWnd, MENU_TIMER_SUB);
    g_subPending = MENU_PAGE_MAIN;
    ReleaseCapture();
    ShowWindow(g_menuWnd, SW_HIDE);
    g_menuHover = -1;
    g_hoverCol = 0;
}

static LRESULT CALLBACK menu_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    int idx;
    int coln;
    int cmd;
    float lx;
    float ly;

    switch (msg) {
    case WM_MOUSEMOVE:
        lx = (float)LP_X(lp) / g_menuScale;
        ly = (float)LP_Y(lp) / g_menuScale;
        idx = menu_hit(lx, ly, &coln);
        if (idx != g_menuHover || coln != g_hoverCol) {
            g_menuHover = idx;
            g_hoverCol = coln;
            menu_paint();
            menu_present();
            menu_hover_update();
        }
        return 0;

    case WM_TIMER:
        if (wp == MENU_TIMER_SUB) {
            int page;

            KillTimer(hwnd, MENU_TIMER_SUB);
            if (g_subPending == MENU_PAGE_MAIN || g_hoverCol != 0 || g_menuHover < 0) return 0;
            page = page_of_group(col_cmd_at(0, g_menuHover));
            if (page == g_subPending) menu_set_sub(page);   /* 还停在那行才展开 */
        }
        return 0;

    case WM_LBUTTONDOWN:
        return 0;

    case WM_LBUTTONUP:
        lx = (float)LP_X(lp) / g_menuScale;
        ly = (float)LP_Y(lp) / g_menuScale;
        idx = menu_hit(lx, ly, &coln);
        if (idx < 0) {
            menu_close();
            return 0;
        }
        cmd = col_cmd_at(coln, idx);
        /* 一级组: 就地展开子列, 菜单不关 */
        if (coln == 0 && page_of_group(cmd) != MENU_PAGE_MAIN) {
            menu_set_sub(page_of_group(cmd));
            return 0;
        }
        /* 换外观: 就地切换并重画勾, 菜单留着, 可以一套套点着对比 */
        if (cmd >= IDM_SKIN_BASE && cmd < IDM_SKIN_BASE + SKIN_COUNT) {
            skin_pick(cmd - IDM_SKIN_BASE);
            menu_paint();
            menu_present();
            return 0;
        }
        menu_close();
        if (cmd) run_menu_command(cmd);
        return 0;

    case WM_RBUTTONUP:
        menu_close();
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

static void menu_open(void)
{
    POINT pt;
    WNDCLASSEX wc;
    int w;
    int h;
    int vx;
    int vy;
    int vw;
    int vh;
    char buf[128];

    GetCursorPos(&pt);
    if (!work_rect_at(pt.x, pt.y, &vx, &vy, &vw, &vh)) get_virtual_rect(&vx, &vy, &vw, &vh);
    quick_build();                        /* 快捷页现算: 只列真能用的 */
    g_menuPage = MENU_PAGE_MAIN;          /* 每次右键都从主菜单开始 */
    g_subSide = 0;
    g_subLand = 0;
    g_subPending = MENU_PAGE_MAIN;
    g_hoverCol = 0;
    g_menuHover = -1;
    w = menu_win_w();
    h = menu_win_h();

    if (!g_menuClassReady) {
        memset(&wc, 0, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = menu_proc;
        wc.hInstance = GetModuleHandleA(NULL);
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.lpszClassName = "ZetaPetMenuWindow";
        RegisterClassEx(&wc);
        g_menuClassReady = 1;
    }
    /* 每次打开都用新窗口: 旧窗口里存的是上一次的像素(可能还是带子列的 322 宽),
       复用它会在 ShowWindow 的那一帧先亮出旧菜单再被覆盖 = 闪一下. 销毁重建成本可忽略. */
    if (g_menuWnd) {
        DestroyWindow(g_menuWnd);
        g_menuWnd = NULL;
    }
    g_menuWnd = CreateWindowEx(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                               "ZetaPetMenuWindow", "ZetaPetMenu", WS_POPUP,
                               0, 0, w, h, NULL, NULL, GetModuleHandleA(NULL), NULL);
    if (!g_menuWnd) {
        dbg_log("menu: window creation failed");
        return;
    }

    /* 先放到光标右下方并让开光标; 某个方向放不下就翻到另一侧, 最后才夹进工作区。 */
    pt.x = pt.x + 6;
    if (pt.x + w > vx + vw) pt.x = pt.x - 12 - w;
    if (pt.x < vx) pt.x = vx;
    if (pt.x + w > vx + vw) pt.x = vx + vw - w;
    pt.y = pt.y + 6;
    if (pt.y + h > vy + vh) pt.y = pt.y - 12 - h;
    if (pt.y < vy) pt.y = vy;
    if (pt.y + h > vy + vh) pt.y = vy + vh - h;
    g_menuX = pt.x;
    g_menuY = pt.y;
    g_anchorX = pt.x;
    g_anchorY = pt.y;

    /* 先把这一帧画完再显示: 否则窗口会先按新尺寸亮起一帧空白/旧内容 */
    if (!menu_rebuild_surface(w, h)) {
        dbg_log("menu: surface failed");
        return;
    }
    menu_paint();
    SetWindowPos(g_menuWnd, HWND_TOPMOST, pt.x, pt.y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    menu_present();
    SetCapture(g_menuWnd);
    sprintf(buf, "menu: open at %d,%d size=%dx%d menu_scale=%.2f pet_scale=%.2f", pt.x, pt.y, w, h, g_menuScale, g_scale);
    dbg_log(buf);
}

/* ---------------- 定时提醒: 数据层 ---------------- */

static void reminders_recount(void)
{
    int i;
    int n;
    int on;

    n = 0;
    on = 0;
    for (i = 0; i < MAX_REMINDERS; i++) {
        if (!g_rem[i].used || !g_rem[i].text[0]) continue;
        n++;
        if (g_rem[i].enabled) on = 1;
    }
    g_remCount = n;
    g_remOn = on;
}

static void reminders_load(void)
{
    char key[32];
    char *p;
    int i;

    memset(g_rem, 0, sizeof(g_rem));
    g_remCount = 0;
    g_remOn = 0;
    if (!g_cfgPath[0]) return;
    for (i = 0; i < MAX_REMINDERS; i++) {
        Reminder *r;
        r = &g_rem[i];
        sprintf(key, "rem%d_used", i);
        if (cfg_get_int(key, 0) == 0) continue;
        r->used = 1;
        sprintf(key, "rem%d_en", i);  r->enabled = cfg_get_int(key, 1);
        sprintf(key, "rem%d_rep", i); r->repeat = cfg_get_int(key, REM_REP_ONCE);
        sprintf(key, "rem%d_y", i);   r->year = cfg_get_int(key, 0);
        sprintf(key, "rem%d_m", i);   r->month = cfg_get_int(key, 0);
        sprintf(key, "rem%d_d", i);   r->day = cfg_get_int(key, 0);
        sprintf(key, "rem%d_w", i);   r->week = cfg_get_int(key, 1);
        sprintf(key, "rem%d_h", i);   r->hour = cfg_get_int(key, 0);
        sprintf(key, "rem%d_mi", i);  r->minute = cfg_get_int(key, 0);
        sprintf(key, "rem%d_s", i);   r->second = cfg_get_int(key, 0);
        sprintf(key, "rem%d_txt", i); cfg_get_str(key, r->text, REM_TEXT_MAX);
        if (r->repeat < 0 || r->repeat > REM_REP_MAX) r->repeat = REM_REP_ONCE;
        if (r->week < 1 || r->week > 0x7F) r->week = 1;   /* week 是位掩码: 周一=1<<0..周日=1<<6 */
        for (p = r->text; *p; p++) if (*p == '\r' || *p == '\n') *p = ' ';
        if (!r->text[0]) r->used = 0;
    }
    reminders_recount();
}

static long long rem_time_key(const SYSTEMTIME *st)
{
    return ((long long)st->wYear * 10000LL + st->wMonth * 100LL + st->wDay) * 1000000LL
         + (long long)st->wHour * 10000LL + st->wMinute * 100LL + st->wSecond;
}

/* 到点就弹气泡 + 播一次互动动画; 单次的触发后自动关掉自己。
   返回本次触发条数, 自检可以直接喂一个伪造的 SYSTEMTIME */
static int reminders_check(const SYSTEMTIME *now)
{
    long long key;
    long long target;
    int fired;
    int dow;
    int i;
    char buf[128];

    if (g_remCount <= 0) return 0;
    key = rem_time_key(now);
    if (g_lastRemKey == 0) g_lastRemKey = key;   /* 首次检查只认当前时刻, 不回放历史 */
    dow = (int)now->wDayOfWeek;
    if (dow == 0) dow = 7;                 /* 周日 = 7, 和界面的「周一到周日」对齐 */
    fired = 0;
    for (i = 0; i < MAX_REMINDERS; i++) {
        Reminder *r;
        r = &g_rem[i];
        if (!r->used || !r->enabled || !r->text[0]) continue;
        if (r->repeat == REM_REP_ONCE) {
            if (r->year != (int)now->wYear || r->month != (int)now->wMonth ||
                r->day != (int)now->wDay) continue;
        } else if (r->repeat == REM_REP_YEARLY) {
            if (r->month != (int)now->wMonth || r->day != (int)now->wDay) continue;
        } else if (r->repeat == REM_REP_WEEKLY) {
            if (!(r->week & (1 << (dow - 1)))) continue;   /* week 是位掩码, 可多选 */
        } else if (r->repeat == REM_REP_MONTHLY) {
            if (r->day != (int)now->wDay) continue;
        }
        /* 目标 key = 今天(或匹配日) + 时分秒; 每小时模式不看设定的时 */
        target = ((long long)now->wYear * 10000LL + (long long)now->wMonth * 100LL + (long long)now->wDay) * 1000000LL
               + (long long)(r->repeat == REM_REP_HOURLY ? (int)now->wHour : r->hour) * 10000LL
               + (long long)r->minute * 100LL + (long long)r->second;
        if (target > key) continue;                       /* 还没到点 */
        if (r->firedKey == target) continue;              /* 已响过 */
        /* 区间匹配: 当前秒总是认; 目标秒落在上次检查之前的只补跳过的秒,
           防止空闲 1000ms 定时器与墙钟错位时整秒丢失 */
        if (target != key && target <= g_lastRemKey) continue;
        r->firedKey = target;
        fired++;
        sprintf(buf, "%s%s", S_FB_REM_DUE_PRE, r->text);
        g_animKind = 2;
        g_animStart = now_sec();
        show_bubble(buf);
        show_reminder_toast(r->text);   /* 头部气泡 + 右下角常驻弹窗 */
        if (r->repeat == REM_REP_ONCE) {
            r->enabled = 0;                 /* 单次的响完就退休 */
            reminders_recount();
            config_save();
        }
    }
    g_lastRemKey = key;                     /* 记下本次检查时刻, 供区间匹配 */
    return fired;
}

static void tick_reminders(void)
{
    SYSTEMTIME st;

    if (!g_remOn) return;                   /* 没有启用的提醒就不必每秒取系统时间 */
    GetLocalTime(&st);
    reminders_check(&st);
}

/* ---------------- 定时提醒: 面板 ---------------- */

#define REM_W 300
#define REM_H 346                    /* 0 条时的最小高度, 实际高度随条数长 */
#define IDC_REM_DATE 2001
#define IDC_REM_TIME 2002
#define IDC_REM_TEXT 2003

typedef struct { int x, y, w, h; } HitBox;

static HWND g_remWnd = NULL;
static HWND g_remDateEdit = NULL;static HWND g_remTimeEdit = NULL;
static HWND g_remTextEdit = NULL;
static HFONT g_remFont = NULL;
static HFONT g_remFontTitle = NULL;
static float g_remS = 1.5f;
static int g_remRepeat = 0;
static int g_remWeek = 1;
static char g_remErr[80] = "";
static int g_remDrag = 0;
static POINT g_remGrab;
static HitBox g_hbRep[6];
static HitBox g_hbWeek[7];
static HitBox g_hbSave;
static HitBox g_hbClose;
static HitBox g_hbRow[MAX_REMINDERS];
static HitBox g_hbRowAct[MAX_REMINDERS];   /* 行尾第一个小按钮: 改 / 确定 */
static HitBox g_hbRowAct2[MAX_REMINDERS];  /* 行尾第二个小按钮: 删 / 取消 */
static int g_hbRowIdx[MAX_REMINDERS];
static int g_hbRowCount = 0;
static int g_remCurH = 0;
static int g_remHintY = 0;
static int g_remHoverRow = -1;      /* 鼠标当前悬停的行序号, -1 表示没有 */
static int g_remConfirmRow = -1;    /* 正等待确认删除的行序号 */
static int g_remEditSlot = -1;      /* 正在改的那一条, 保存时覆盖它而不是新加 */
static int g_remTracked = 0;        /* 是否已挂 WM_MOUSELEAVE 跟踪 */

#define RS(v) ((int)((float)(v) * g_remS + 0.5f))

static int rem_parse_date(const char *s, int *y, int *m, int *d)
{
    int a;
    int b;
    int c;

    while (*s == ' ') s++;
    a = 0;
    b = 0;
    c = 0;
    if (sscanf(s, "%d-%d-%d", &a, &b, &c) != 3 &&
        sscanf(s, "%d/%d/%d", &a, &b, &c) != 3 &&
        sscanf(s, "%d.%d.%d", &a, &b, &c) != 3) return 0;
    if (a < 2000 || a > 2100) return 0;
    if (b < 1 || b > 12) return 0;
    if (c < 1 || c > 31) return 0;
    *y = a;
    *m = b;
    *d = c;
    return 1;
}

static int rem_parse_time(const char *s, int *h, int *mi, int *sec)
{
    int a;
    int b;
    int c;

    while (*s == ' ') s++;
    a = 0;
    b = 0;
    c = 0;
    *sec = 0;
    if (sscanf(s, "%d:%d:%d", &a, &b, &c) == 3) {
        /* 三个都给了 */
    } else if (sscanf(s, "%d:%d", &a, &b) == 2) {
        c = 0;
    } else {
        return 0;
    }
    if (a < 0 || a > 23) return 0;
    if (b < 0 || b > 59) return 0;
    if (c < 0 || c > 59) return 0;
    *h = a;
    *mi = b;
    *sec = c;
    return 1;
}

static int rem_need_height(void)
{
    int h;
    h = RS(306) + g_hbRowCount * RS(22) + RS(36);
    if (h < RS(REM_H)) h = RS(REM_H);
    return h;
}

static void rem_set_region(HWND h, int w, int hh)
{
    HRGN rgn;
    rgn = CreateRoundRectRgn(0, 0, w + 1, hh + 1, RS(18), RS(18));
    SetWindowRgn(h, rgn, TRUE);
}

/* 面板是普通窗口, 列表条数一变就改窗口高度: 少的时候矮, 6 条时足够高,
   不会出现第 4 条被底部提示压住的情况 */
static void rem_fit_height(void)
{
    int needH;
    RECT wr;
    int vx;
    int vy;
    int vw;
    int vh;
    int ny;

    if (!g_remWnd) return;
    needH = rem_need_height();
    if (needH == g_remCurH) return;
    g_remCurH = needH;
    GetWindowRect(g_remWnd, &wr);
    ny = wr.top;
    if (work_rect_at(wr.left + 10, wr.top + 10, &vx, &vy, &vw, &vh)) {
        if (ny + needH > vy + vh) ny = vy + vh - needH;
        if (ny < vy) ny = vy;
    }
    SetWindowPos(g_remWnd, HWND_TOPMOST, wr.left, ny, RS(REM_W), needH, SWP_NOACTIVATE);
    rem_set_region(g_remWnd, RS(REM_W), needH);
}

static void rem_layout(void)
{
    int i;
    int bw;

    g_remS = g_uiScale;
    /* 6 个模式, 3 个一排: 单次/每天/每周, 每月/每小时/每年 */
    bw = RS(86);
    for (i = 0; i < 6; i++) {
        g_hbRep[i].x = RS(16) + (i % 3) * (bw + RS(4));
        g_hbRep[i].y = RS(108) + (i / 3) * RS(28);
        g_hbRep[i].w = bw;
        g_hbRep[i].h = RS(24);
    }
    bw = RS(36);
    for (i = 0; i < 7; i++) {
        g_hbWeek[i].x = RS(16) + i * (bw + RS(3));
        g_hbWeek[i].y = RS(168);
        g_hbWeek[i].w = bw;
        g_hbWeek[i].h = RS(24);
    }
    g_hbSave.x = RS(16);
    g_hbSave.y = RS(234);
    g_hbSave.w = RS(130);
    g_hbSave.h = RS(28);
    g_hbClose.x = RS(154);
    g_hbClose.y = RS(234);
    g_hbClose.w = RS(130);
    g_hbClose.h = RS(28);

    g_hbRowCount = 0;
    for (i = 0; i < MAX_REMINDERS; i++) {
        if (!g_rem[i].used || !g_rem[i].text[0]) continue;
        g_hbRow[g_hbRowCount].x = RS(16);
        g_hbRow[g_hbRowCount].y = RS(306) + g_hbRowCount * RS(22);
        g_hbRow[g_hbRowCount].w = RS(268);
        g_hbRow[g_hbRowCount].h = RS(20);
        g_hbRowIdx[g_hbRowCount] = i;
        /* 行尾两个小按钮; 确认删除态时换成「确定/取消」, 更宽一点 */
        g_hbRowAct[g_hbRowCount].x = RS(220);
        g_hbRowAct[g_hbRowCount].y = RS(306) + g_hbRowCount * RS(22) + RS(1);
        g_hbRowAct[g_hbRowCount].w = RS(30);
        g_hbRowAct[g_hbRowCount].h = RS(18);
        g_hbRowAct2[g_hbRowCount].x = RS(254);
        g_hbRowAct2[g_hbRowCount].y = g_hbRowAct[g_hbRowCount].y;
        g_hbRowAct2[g_hbRowCount].w = RS(30);
        g_hbRowAct2[g_hbRowCount].h = RS(18);
        g_hbRowCount++;
    }
    g_remHintY = RS(306) + g_hbRowCount * RS(22) + RS(8);
    rem_fit_height();
}

/* 面板按钮的公共画法: 圆角 + 1px 描边 + 居中一个标签, 配色由调用方给 */
static void panel_draw_btn(HDC hdc, HitBox *b, const char *label, int radius,
                           COLORREF fill, COLORREF edge, COLORREF text, HFONT font)
{
    RECT r;
    HBRUSH br;
    HPEN pen;
    HGDIOBJ ob;
    HGDIOBJ op;

    r.left = b->x;
    r.top = b->y;
    r.right = b->x + b->w;
    r.bottom = b->y + b->h;
    br = CreateSolidBrush(fill);
    pen = CreatePen(PS_SOLID, 1, edge);
    ob = SelectObject(hdc, br);
    op = SelectObject(hdc, pen);
    RoundRect(hdc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pen);
    SelectObject(hdc, font);
    SetTextColor(hdc, text);
    DrawTextW(hdc, wide(label), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void rem_draw_btn(HDC hdc, HitBox *b, const char *label, int active, int dim, HFONT font)
{
    panel_draw_btn(hdc, b, label, RS(8),
                   active ? RGB(61, 139, 255) : (dim ? RGB(247, 249, 252) : RGB(240, 246, 253)),
                   active ? RGB(61, 139, 255) : (dim ? RGB(232, 238, 246) : RGB(207, 226, 255)),
                   active ? RGB(255, 255, 255) : (dim ? RGB(178, 192, 210) : RGB(22, 35, 58)),
                   font);
}

/* 列表行: 空间有限, 只显示标题; 触发时机(循环/时间)在编辑面板里看 */
static void rem_format_line(char *out, int cap, const Reminder *r)
{
    lstrcpynA(out, r->text, cap);
    out[cap - 1] = 0;
}

/* 确认删除时那一行的两个按钮比平时宽, 单独算 */
static void rem_confirm_boxes(int row, HitBox *yes, HitBox *no)
{
    int y;
    y = RS(306) + row * RS(22) + RS(1);
    yes->x = RS(188);
    yes->y = y;
    yes->w = RS(46);
    yes->h = RS(18);
    no->x = RS(238);
    no->y = y;
    no->w = RS(46);
    no->h = RS(18);
}

static void rem_paint(HWND hwnd, HDC hdc)
{
    RECT rc;
    RECT r;
    HBRUSH br;
    HPEN pen;
    HGDIOBJ ob;
    HGDIOBJ op;
    int i;
    char line[128];

    GetClientRect(hwnd, &rc);
    br = CreateSolidBrush(RGB(250, 252, 255));
    pen = CreatePen(PS_SOLID, 1, RGB(207, 226, 255));
    ob = SelectObject(hdc, br);
    op = SelectObject(hdc, pen);
    RoundRect(hdc, 0, 0, rc.right, rc.bottom, RS(18), RS(18));
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pen);

    SetBkMode(hdc, TRANSPARENT);

    SelectObject(hdc, g_remFontTitle);
    SetTextColor(hdc, RGB(22, 35, 58));
    r.left = RS(16);
    r.top = RS(10);
    r.right = rc.right - RS(16);
    r.bottom = RS(38);
    DrawTextW(hdc, wide(S_REM_TITLE), -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* 重复模式 */
    rem_draw_btn(hdc, &g_hbRep[0], S_REM_ONCE, g_remRepeat == REM_REP_ONCE, 0, g_remFont);
    rem_draw_btn(hdc, &g_hbRep[1], S_REM_DAILY, g_remRepeat == REM_REP_DAILY, 0, g_remFont);
    rem_draw_btn(hdc, &g_hbRep[2], S_REM_WEEKLY, g_remRepeat == REM_REP_WEEKLY, 0, g_remFont);
    rem_draw_btn(hdc, &g_hbRep[3], S_REM_MONTHLY, g_remRepeat == REM_REP_MONTHLY, 0, g_remFont);
    rem_draw_btn(hdc, &g_hbRep[4], S_REM_HOURLY, g_remRepeat == REM_REP_HOURLY, 0, g_remFont);
    rem_draw_btn(hdc, &g_hbRep[5], S_REM_YEARLY, g_remRepeat == REM_REP_YEARLY, 0, g_remFont);

    /* 周几常驻显示, 不是「每周」时就压成灰的, 免得布局空一大块 */
    {
        static const char *const WNAME[7] = {
            S_REM_W1, S_REM_W2, S_REM_W3, S_REM_W4, S_REM_W5, S_REM_W6, S_REM_W7
        };
        int dim;
        dim = (g_remRepeat != REM_REP_WEEKLY);
        for (i = 0; i < 7; i++) {
            rem_draw_btn(hdc, &g_hbWeek[i], WNAME[i],
                         (!dim && (g_remWeek & (1 << i))), dim, g_remFont);
        }
    }

    rem_draw_btn(hdc, &g_hbSave, S_REM_SAVE, 1, 0, g_remFont);
    rem_draw_btn(hdc, &g_hbClose, S_REM_CLOSE, 0, 0, g_remFont);

    if (g_remErr[0]) {
        SelectObject(hdc, g_remFont);
        SetTextColor(hdc, RGB(200, 60, 60));
        r.left = RS(16);
        r.top = RS(268);
        r.right = rc.right - RS(16);
        r.bottom = RS(288);
        DrawTextW(hdc, wide(g_remErr), -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    /* 已设置的提醒 */
    SelectObject(hdc, g_remFont);
    SetTextColor(hdc, RGB(90, 110, 140));
    r.left = RS(16);
    r.top = RS(288);
    r.right = rc.right - RS(16);
    r.bottom = RS(304);
    DrawTextW(hdc, wide(g_hbRowCount ? S_REM_DEL_HINT : S_REM_EMPTY), -1, &r,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    for (i = 0; i < g_hbRowCount; i++) {
        Reminder *rr;
        int hot;
        HitBox yb;
        HitBox nb;
        RECT back;

        rr = &g_rem[g_hbRowIdx[i]];
        hot = (g_remHoverRow == i);
        if (hot) {                          /* 悬停才铺底色和按钮, 平时只有一行干净的字 */
            back.left = RS(12);
            back.top = g_hbRow[i].y - RS(1);
            back.right = RS(288);
            back.bottom = g_hbRow[i].y + g_hbRow[i].h + RS(1);
            br = CreateSolidBrush(g_remConfirmRow == i ? RGB(253, 240, 240) : RGB(235, 244, 255));
            FillRect(hdc, &back, br);
            DeleteObject(br);
        }
        rem_format_line(line, sizeof(line), rr);
        r.left = g_hbRow[i].x + RS(4);
        r.top = g_hbRow[i].y;
        r.bottom = g_hbRow[i].y + g_hbRow[i].h;
        SetTextColor(hdc, RGB(22, 35, 58));
        if (g_remConfirmRow == i) {         /* 删除前先在这一行里问一次 */
            r.right = RS(182);
            DrawTextW(hdc, wide(S_REM_CONFIRM), -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            rem_confirm_boxes(i, &yb, &nb);
            rem_draw_btn(hdc, &yb, S_REM_YES, 1, 0, g_remFont);
            rem_draw_btn(hdc, &nb, S_REM_NO, 0, 0, g_remFont);
        } else {
            r.right = RS(214);
            DrawTextW(hdc, wide(line), -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            if (hot) {
                rem_draw_btn(hdc, &g_hbRowAct[i], S_REM_EDIT, 0, 0, g_remFont);
                rem_draw_btn(hdc, &g_hbRowAct2[i], S_REM_DEL, 0, 0, g_remFont);
            }
        }
    }

    SelectObject(hdc, g_remFont);
    SetTextColor(hdc, RGB(120, 140, 170));
    r.left = RS(16);
    r.top = g_remHintY;
    r.right = rc.right - RS(16);
    r.bottom = g_remHintY + RS(16);
    DrawTextW(hdc, wide(S_REM_HINT), -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

static int rem_hit(const HitBox *b, int x, int y)
{
    return (x >= b->x && x < b->x + b->w && y >= b->y && y < b->y + b->h);
}

/* 鼠标在哪一行上就只给那一行露按钮; 移开就把 hover 状态和待确认状态一起清掉 */
static void rem_hover_update(HWND hwnd, int x, int y)
{
    int i;
    int h;

    h = -1;
    for (i = 0; i < g_hbRowCount; i++) {
        if (rem_hit(&g_hbRow[i], x, y)) {
            h = i;
            break;
        }
    }
    if (h == g_remHoverRow && (g_remConfirmRow < 0 || g_remConfirmRow == h)) return;
    g_remHoverRow = h;
    if (g_remConfirmRow >= 0 && g_remConfirmRow != h) g_remConfirmRow = -1;
    InvalidateRect(hwnd, NULL, TRUE);
}

/* 「改」: 把这一条回填到表单, 保存时覆盖它而不是新加一条 */
static void rem_begin_edit(int slot)
{
    Reminder *r;
    WCHAR wbuf[REM_TEXT_MAX + 8];
    char buf[32];

    if (slot < 0 || slot >= MAX_REMINDERS || !g_rem[slot].used) return;
    r = &g_rem[slot];
    g_remEditSlot = slot;
    sprintf(buf, "%04d-%02d-%02d", r->year, r->month, r->day);
    SetWindowTextA(g_remDateEdit, buf);
    sprintf(buf, "%02d:%02d:%02d", r->hour, r->minute, r->second);
    SetWindowTextA(g_remTimeEdit, buf);
    MultiByteToWideChar(CP_UTF8, 0, r->text, -1, wbuf, REM_TEXT_MAX + 4);
    wbuf[REM_TEXT_MAX + 3] = 0;
    SetWindowTextW(g_remTextEdit, wbuf);
    g_remRepeat = r->repeat;
    if (g_remRepeat < 0 || g_remRepeat > REM_REP_MAX) g_remRepeat = REM_REP_ONCE;
    g_remWeek = r->week;
    if (g_remWeek < 1 || g_remWeek > 0x7F) g_remWeek = 1;
    g_remErr[0] = 0;
    g_remConfirmRow = -1;
    rem_layout();
    InvalidateRect(g_remWnd, NULL, TRUE);
}

static void rem_save_from_ui(void)
{
    WCHAR wbuf[REM_TEXT_MAX + 8];
    char date[32];
    char tm[32];
    char text[REM_TEXT_MAX];
    int y;
    int m;
    int d;
    int hh;
    int mi;
    int ss;
    int i;
    int slot;
    Reminder *r;

    date[0] = 0;
    tm[0] = 0;
    text[0] = 0;
    if (g_remDateEdit) GetWindowTextA(g_remDateEdit, date, sizeof(date));
    if (g_remTimeEdit) GetWindowTextA(g_remTimeEdit, tm, sizeof(tm));
    if (g_remTextEdit) GetWindowTextW(g_remTextEdit, wbuf, REM_TEXT_MAX + 4);
    /* 缓冲不足(超过 20 个汉字)时 API 失败返回 0, 必须显式补 null 结尾 */
    if (WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, text, REM_TEXT_MAX, NULL, NULL) <= 0)
        text[REM_TEXT_MAX - 1] = 0;
    if (!text[0]) {
        lstrcpynA(g_remErr, S_REM_ERR_TEXT, sizeof(g_remErr));
        InvalidateRect(g_remWnd, NULL, TRUE);
        return;
    }
    if (!rem_parse_time(tm, &hh, &mi, &ss)) {
        lstrcpynA(g_remErr, S_REM_ERR_TIME, sizeof(g_remErr));
        InvalidateRect(g_remWnd, NULL, TRUE);
        return;
    }
    if (!rem_parse_date(date, &y, &m, &d)) {
        SYSTEMTIME st;
        if (g_remRepeat == REM_REP_ONCE || g_remRepeat == REM_REP_YEARLY) {
            lstrcpynA(g_remErr, S_REM_ERR_DATE, sizeof(g_remErr));
            InvalidateRect(g_remWnd, NULL, TRUE);
            return;
        }
        if (g_remRepeat == REM_REP_WEEKLY && (g_remWeek & 0x7F) == 0) {
            lstrcpynA(g_remErr, S_REM_ERR_WEEK, sizeof(g_remErr));
            InvalidateRect(g_remWnd, NULL, TRUE);
            return;
        }
        GetLocalTime(&st);          /* 每天/每周/每月/每小时 不看年月日, 用今天兜底 */
        y = (int)st.wYear;
        m = (int)st.wMonth;
        d = (int)st.wDay;
    }

    slot = -1;
    if (g_remEditSlot >= 0 && g_remEditSlot < MAX_REMINDERS && g_rem[g_remEditSlot].used) {
        slot = g_remEditSlot;               /* 从「改」进来的, 覆盖原来那条 */
    } else {
        for (i = 0; i < MAX_REMINDERS; i++) {
            if (!g_rem[i].used) {
                slot = i;
                break;
            }
        }
        if (slot < 0) {
            lstrcpynA(g_remErr, S_REM_FULL, sizeof(g_remErr));
            InvalidateRect(g_remWnd, NULL, TRUE);
            return;
        }
    }

    r = &g_rem[slot];
    r->used = 1;
    r->enabled = 1;
    r->repeat = g_remRepeat;
    r->year = y;
    r->month = m;
    r->day = d;
    r->week = g_remWeek;
    r->hour = hh;
    r->minute = mi;
    r->second = ss;
    r->firedKey = 0;
    lstrcpynA(r->text, text, REM_TEXT_MAX);

    g_remErr[0] = 0;
    g_remEditSlot = -1;
    g_remConfirmRow = -1;
    reminders_recount();
    config_save();
    if (g_remTextEdit) SetWindowTextW(g_remTextEdit, L"");
    show_bubble(S_REM_SAVED);
    rem_layout();
    InvalidateRect(g_remWnd, NULL, TRUE);
}

static void rem_delete(int slot)
{
    if (slot < 0 || slot >= MAX_REMINDERS) return;
    g_rem[slot].used = 0;
    g_rem[slot].text[0] = 0;
    g_rem[slot].enabled = 0;
    g_remErr[0] = 0;
    if (g_remEditSlot == slot) g_remEditSlot = -1;
    g_remConfirmRow = -1;
    g_remHoverRow = -1;
    reminders_recount();
    config_save();
    rem_layout();
    InvalidateRect(g_remWnd, NULL, TRUE);
}

static LRESULT CALLBACK rem_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    int x;
    int y;
    int i;
    POINT cp;

    switch (msg) {
    case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc;
            hdc = BeginPaint(hwnd, &ps);
            rem_paint(hwnd, hdc);
            EndPaint(hwnd, &ps);
        }
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_LBUTTONDOWN:
        x = LP_X(lp);
        y = LP_Y(lp);
        if (y < RS(36)) {              /* 标题条按住就能拖这个面板 */
            RECT wr;
            GetCursorPos(&cp);
            GetWindowRect(hwnd, &wr);
            g_remGrab.x = cp.x - wr.left;
            g_remGrab.y = cp.y - wr.top;
            g_remDrag = 1;
            SetCapture(hwnd);
            return 0;
        }
        if (rem_hit(&g_hbSave, x, y)) {
            rem_save_from_ui();
            return 0;
        }
        if (rem_hit(&g_hbClose, x, y)) {
            DestroyWindow(hwnd);
            return 0;
        }
        for (i = 0; i < 6; i++) {
            if (rem_hit(&g_hbRep[i], x, y)) {
                g_remRepeat = i;
                g_remErr[0] = 0;
                g_remConfirmRow = -1;
                InvalidateRect(hwnd, NULL, TRUE);
                return 0;
            }
        }
        if (g_remRepeat == REM_REP_WEEKLY) {
            for (i = 0; i < 7; i++) {
                if (rem_hit(&g_hbWeek[i], x, y)) {
                    g_remWeek ^= (1 << i);        /* 多选: 点一下切一天 */
                    if (g_remWeek == 0) g_remWeek = (1 << i);   /* 不许一天都不选 */
                    g_remConfirmRow = -1;
                    InvalidateRect(hwnd, NULL, TRUE);
                    return 0;
                }
            }
        }
        if (g_remConfirmRow >= 0 && g_remConfirmRow < g_hbRowCount) {
            HitBox yb;
            HitBox nb;
            rem_confirm_boxes(g_remConfirmRow, &yb, &nb);
            if (rem_hit(&yb, x, y)) {                 /* 确定删除 */
                rem_delete(g_hbRowIdx[g_remConfirmRow]);
                return 0;
            }
            if (rem_hit(&nb, x, y)) {                 /* 取消 */
                g_remConfirmRow = -1;
                InvalidateRect(hwnd, NULL, TRUE);
                return 0;
            }
            g_remConfirmRow = -1;                     /* 点别处就当撤销 */
            InvalidateRect(hwnd, NULL, TRUE);
            return 0;
        }
        for (i = 0; i < g_hbRowCount; i++) {
            if (rem_hit(&g_hbRowAct[i], x, y)) {      /* 改 */
                rem_begin_edit(g_hbRowIdx[i]);
                return 0;
            }
            if (rem_hit(&g_hbRowAct2[i], x, y)) {     /* 删: 先在这一行里问一次 */
                g_remConfirmRow = i;
                InvalidateRect(hwnd, NULL, TRUE);
                return 0;
            }
        }
        return 0;

    case WM_MOUSEMOVE:
        if (g_remDrag) {
            GetCursorPos(&cp);
            SetWindowPos(hwnd, NULL, cp.x - g_remGrab.x, cp.y - g_remGrab.y, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        rem_hover_update(hwnd, LP_X(lp), LP_Y(lp));
        if (!g_remTracked) {                          /* 只为收 WM_MOUSELEAVE 跟踪一次 */
            typedef struct { DWORD cbSize; DWORD dwFlags; HWND hwndTrack; DWORD dwHoverTime; } TME_LOCAL;
            typedef BOOL (WINAPI *PFN_TME)(void *);
            PFN_TME tme;
            tme = (PFN_TME)GetProcAddress(GetModuleHandleA("user32.dll"), "TrackMouseEvent");
            if (tme) {
                TME_LOCAL t;
                t.cbSize = sizeof(t);
                t.dwFlags = 0x00000002;   /* TME_LEAVE */
                t.hwndTrack = hwnd;
                t.dwHoverTime = 0;
                tme(&t);
                g_remTracked = 1;
            }
        }
        return 0;

    case 0x02A3:                                      /* WM_MOUSELEAVE */
        g_remTracked = 0;
        g_remHoverRow = -1;
        g_remConfirmRow = -1;
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;

    case WM_LBUTTONUP:
        if (g_remDrag) {
            g_remDrag = 0;
            ReleaseCapture();
        }
        return 0;

    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;

    case WM_DESTROY:
        g_remWnd = NULL;
        g_remDateEdit = NULL;
        g_remTimeEdit = NULL;
        g_remTextEdit = NULL;
        g_remHoverRow = -1;
        g_remConfirmRow = -1;
        g_remEditSlot = -1;
        g_remTracked = 0;
        if (g_remFont) { DeleteObject(g_remFont); g_remFont = NULL; }
        if (g_remFontTitle) { DeleteObject(g_remFontTitle); g_remFontTitle = NULL; }
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

/* ---------------- 便笺: 多条记录, 双击角色或菜单打开 ----------------
   列表态: 点行进编辑 / 行内 × 删除(行内二次确认) / 底部新建;
   编辑态: 保存 / 取消(新建) / 删除(已有)。
   notes.txt 按 ===NOTE=== 行分块存多条; 旧的单条纯文本读入时自动并入第一条。 */

#define NOTE_W 300
#define NOTE_TITLE_H 34
#define NOTE_ROW_H 40
#define NOTE_EDIT_H 220
#define NOTE_TEXT_MAX 1024
#define MAX_NOTES 20
#define IDC_NOTE_EDIT 3001

#define NS(v) ((int)((float)(v) * g_uiScale + 0.5f))

typedef struct { char text[NOTE_TEXT_MAX]; } Note;

static HWND g_noteWnd = NULL;
static HWND g_noteEdit = NULL;
static HFONT g_noteFont = NULL;
static HFONT g_noteFontTitle = NULL;
static HBRUSH g_notePaperBrush = NULL;
static HBRUSH g_noteTitleBrush = NULL;
static POINT g_noteGrab;
static int g_noteDrag = 0;
static Note g_notes[MAX_NOTES];
static int g_noteCount = 0;
static int g_noteView = 0;      /* 0 列表, 1 编辑 */
static int g_noteEditIdx = -1;  /* 正在编辑的下标, -1 = 新建 */
static int g_noteConfirm = -1;  /* 待确认删除的行 */

static COLORREF note_paper_rgb(void) { return RGB(255, 246, 184); }

/* 命中区域, note_paint 里随布局刷新 */
static RECT g_hbNoteRow[MAX_NOTES];
static RECT g_hbNoteDel[MAX_NOTES];
static RECT g_hbNoteConfirmYes;
static RECT g_hbNoteConfirmNo;
static RECT g_hbNoteNew;
static RECT g_hbNoteSave;
static RECT g_hbNoteCancel;

static int note_hit(const RECT *r, int x, int y)
{
    return x >= r->left && x < r->right && y >= r->top && y < r->bottom;
}

static void notes_push(const char *text)
{
    if (g_noteCount >= MAX_NOTES || !text || !text[0]) return;
    lstrcpynA(g_notes[g_noteCount].text, text, NOTE_TEXT_MAX);
    g_noteCount++;
}

static void notes_del(int idx)
{
    if (idx < 0 || idx >= g_noteCount) return;
    memmove(&g_notes[idx], &g_notes[idx + 1], (size_t)(g_noteCount - idx - 1) * sizeof(Note));
    g_noteCount--;
}

/* 每条一个 ===NOTE=== 分块; 分块内存原文换行 */
static void notes_save(void)
{
    FILE *f;
    int i;
    size_t len;

    if (!g_notePath[0]) return;
    if (g_diagMode && lstrcmpiA(g_notePath, g_userNote) == 0) return;
    f = fopen(g_notePath, "wb");
    if (!f) return;
    for (i = 0; i < g_noteCount; i++) {
        if (!g_notes[i].text[0]) continue;
        fputs("===NOTE===\n", f);
        fputs(g_notes[i].text, f);
        len = strlen(g_notes[i].text);
        if (len == 0 || g_notes[i].text[len - 1] != '\n') fputc('\n', f);
    }
    fclose(f);
}

static void notes_load(void)
{
    FILE *f;
    char line[NOTE_TEXT_MAX];
    char cur[NOTE_TEXT_MAX];
    int len = 0;
    int inNote = 0;
    long sz;

    g_noteCount = 0;
    cur[0] = 0;
    if (!g_notePath[0]) return;
    f = fopen(g_notePath, "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 512 * 1024) { fclose(f); return; }
    while (fgets(line, sizeof(line), f)) {
        int n = (int)strlen(line);
        while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        if (lstrcmpA(line, "===NOTE===") == 0) {
            if (inNote && cur[0]) notes_push(cur);   /* 丢弃纯空块 */
            inNote = 1;
            len = 0;
            cur[0] = 0;
            continue;
        }
        if (!inNote) {
            inNote = 1;               /* 旧的单条纯文本: 整个文件并入第一条 */
            len = 0;
            cur[0] = 0;
        }
        if (len + n + 2 < NOTE_TEXT_MAX) {
            lstrcpyA(cur + len, line);
            len += n;
            cur[len++] = '\n';
            cur[len] = 0;
        }
    }
    if (inNote && cur[0]) notes_push(cur);
    fclose(f);
}

/* 便笺总数变化 / 视图切换后: 窗口高度自适应 + 圆角重设 + EDIT 摆位 */
static void note_relayout(HWND hwnd)
{
    int w = NS(NOTE_W);
    int h;
    HRGN rgn;

    if (g_noteView == 0) {
        h = NS(NOTE_TITLE_H + 10);
        h += (g_noteCount > 0) ? g_noteCount * NS(NOTE_ROW_H) : NS(40);
        h += NS(10) + NS(30) + NS(12);
    } else {
        h = NS(NOTE_TITLE_H + 8) + NS(NOTE_EDIT_H) + NS(12) + NS(30) + NS(14);
    }
    SetWindowPos(hwnd, NULL, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    rgn = CreateRoundRectRgn(0, 0, w + 1, h + 1, NS(14), NS(14));
    SetWindowRgn(hwnd, rgn, TRUE);
    if (g_noteEdit) {
        if (g_noteView == 1) {
            SetWindowPos(g_noteEdit, NULL, NS(12), NS(NOTE_TITLE_H + 8),
                         w - NS(24), NS(NOTE_EDIT_H), SWP_NOZORDER | SWP_NOACTIVATE);
            ShowWindow(g_noteEdit, SW_SHOW);
        } else {
            ShowWindow(g_noteEdit, SW_HIDE);
        }
    }
    InvalidateRect(hwnd, NULL, TRUE);
}

static void note_begin_edit(HWND hwnd, int idx)
{
    WCHAR wbuf[NOTE_TEXT_MAX];
    int n;

    if (idx >= g_noteCount) idx = -1;
    g_noteView = 1;
    g_noteEditIdx = idx;
    g_noteConfirm = -1;
    if (g_noteEdit) {
        wbuf[0] = 0;
        if (idx >= 0)
            MultiByteToWideChar(CP_UTF8, 0, g_notes[idx].text, -1, wbuf, NOTE_TEXT_MAX - 1);
        SetWindowTextW(g_noteEdit, wbuf);
        SendMessageW(g_noteEdit, EM_SETLIMITTEXT, NOTE_TEXT_MAX - 64, 0);
    }
    note_relayout(hwnd);
    if (g_noteEdit) SetFocus(g_noteEdit);
}

static void note_back_list(HWND hwnd)
{
    g_noteView = 0;
    g_noteEditIdx = -1;
    g_noteConfirm = -1;
    note_relayout(hwnd);
}

/* EDIT 内容 -> g_notes -> 落盘; 空文本直接不保存 */
static void note_commit(HWND hwnd)
{
    int len;
    WCHAR *w;
    char *u;

    if (!g_noteEdit) { note_back_list(hwnd); return; }
    len = GetWindowTextLengthW(g_noteEdit);
    if (len < 0) len = 0;
    w = (WCHAR *)malloc(((size_t)len + 1) * sizeof(WCHAR));
    u = (char *)malloc((size_t)len * 3 + 8);
    if (w && u) {
        GetWindowTextW(g_noteEdit, w, len + 1);
        if (WideCharToMultiByte(CP_UTF8, 0, w, -1, u, len * 3 + 7, NULL, NULL) > 0 && u[0]) {
            if (g_noteEditIdx >= 0 && g_noteEditIdx < g_noteCount) {
                lstrcpynA(g_notes[g_noteEditIdx].text, u, NOTE_TEXT_MAX);
            } else {
                notes_push(u);
            }
            notes_save();
            show_bubble(S_NOTE_SAVED);
        }
    }
    free(w);
    free(u);
    note_back_list(hwnd);
}

static void note_delete(HWND hwnd, int idx)
{
    if (idx < 0 || idx >= g_noteCount) return;
    notes_del(idx);
    notes_save();
    show_bubble(S_NOTE_DELETED);
    note_back_list(hwnd);
}

/* 单行文本, 超宽从尾部删字 (小行宽, O(n^2) 无所谓) */
static void note_draw_clip(HDC hdc, const WCHAR *s, int x, int y, int maxw)
{
    SIZE sz;
    int len = lstrlenW(s);

    while (len > 0) {
        GetTextExtentPoint32W(hdc, s, len, &sz);
        if (sz.cx <= maxw) break;
        len--;
    }
    TextOutW(hdc, x, y, s, len);
}

/* 便签上的深蓝小按钮 */
static void note_draw_btn(HDC hdc, const RECT *r, const char *label, COLORREF bg, COLORREF fg)
{
    RECT tr;
    HBRUSH b;
    WCHAR wt[48];
    int nw;

    tr = *r;
    b = CreateSolidBrush(bg);
    FillRect(hdc, &tr, b);
    DeleteObject(b);
    nw = MultiByteToWideChar(CP_UTF8, 0, label, -1, wt, 47);
    if (nw > 0) nw--;
    {
        SIZE sz;
        HFONT of = (HFONT)SelectObject(hdc, g_noteFont);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, fg);
        GetTextExtentPoint32W(hdc, wt, nw, &sz);
        TextOutW(hdc, r->left + ((r->right - r->left) - sz.cx) / 2,
                 r->top + ((r->bottom - r->top) - sz.cy) / 2, wt, nw);
        SelectObject(hdc, of);
    }
}

static void note_paint(HWND hwnd, HDC hdc)
{
    RECT r;
    RECT tr;
    int w;
    int h;
    int i;
    int rowY;
    int btnY;
    HFONT of;
    HPEN pen;
    HPEN open_pen;
    WCHAR wtitle[32];
    WCHAR wsum[NOTE_TEXT_MAX];
    int nw;

    (void)hwnd;
    GetClientRect(hwnd, &r);
    w = r.right;
    h = r.bottom;
    FillRect(hdc, &r, g_notePaperBrush);
    pen = CreatePen(PS_SOLID, 1, RGB(226, 208, 130));
    open_pen = (HPEN)SelectObject(hdc, pen);
    Rectangle(hdc, r.left, r.top, r.right - 1, r.bottom - 1);   /* 描一圈纸边 */
    SelectObject(hdc, open_pen);
    DeleteObject(pen);

    tr.left = r.left;
    tr.top = r.top;
    tr.right = r.right;
    tr.bottom = r.top + NS(NOTE_TITLE_H);
    FillRect(hdc, &tr, g_noteTitleBrush);

    nw = MultiByteToWideChar(CP_UTF8, 0, S_NOTE_TITLE, -1, wtitle, 31);
    if (nw > 0) nw--;
    of = (HFONT)SelectObject(hdc, g_noteFontTitle);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));
    TextOutW(hdc, NS(14), NS(7), wtitle, nw);
    SelectObject(hdc, of);

    /* × 关闭钮: 两条短斜线 */
    pen = CreatePen(PS_SOLID, 2, RGB(255, 255, 255));
    open_pen = (HPEN)SelectObject(hdc, pen);
    i = NS(22);
    MoveToEx(hdc, w - i - NS(8), NS(10), NULL);
    LineTo(hdc, w - i + NS(6), NS(24));
    MoveToEx(hdc, w - i + NS(6), NS(10), NULL);
    LineTo(hdc, w - i - NS(8), NS(24));
    SelectObject(hdc, open_pen);
    DeleteObject(pen);

    if (g_noteView == 1) {
        /* 编辑态: 保存 + 取消(新建) / 删除(已有) */
        btnY = h - NS(42);
        g_hbNoteSave.left = w / 2 - NS(96);
        g_hbNoteSave.right = w / 2 - NS(8);
        g_hbNoteSave.top = btnY;
        g_hbNoteSave.bottom = btnY + NS(28);
        g_hbNoteCancel.left = w / 2 + NS(8);
        g_hbNoteCancel.right = w / 2 + NS(96);
        g_hbNoteCancel.top = btnY;
        g_hbNoteCancel.bottom = btnY + NS(28);
        note_draw_btn(hdc, &g_hbNoteSave, S_REM_SAVE, RGB(14, 26, 51), RGB(255, 255, 255));
        note_draw_btn(hdc, &g_hbNoteCancel,
                      (g_noteEditIdx >= 0) ? S_REM_DEL : S_NOTE_CANCEL,
                      (g_noteEditIdx >= 0) ? RGB(178, 60, 46) : RGB(120, 128, 110),
                      RGB(255, 255, 255));
        SelectObject(hdc, of);
        return;
    }

    /* 列表态 */
    rowY = NS(NOTE_TITLE_H + 10);
    if (g_noteCount == 0) {
        WCHAR wempty[64];
        int ne = MultiByteToWideChar(CP_UTF8, 0, S_NOTE_EMPTY, -1, wempty, 63);
        if (ne > 0) ne--;
        SetTextColor(hdc, RGB(150, 132, 60));
        {
            SIZE sz;
            GetTextExtentPoint32W(hdc, wempty, ne, &sz);
            TextOutW(hdc, w / 2 - sz.cx / 2, rowY + NS(10), wempty, ne);
        }
    }
    for (i = 0; i < g_noteCount; i++) {
        int confirm = (g_noteConfirm == i);
        RECT rr;

        rr.left = NS(12);
        rr.right = w - NS(12);
        rr.top = rowY;
        rr.bottom = rowY + NS(NOTE_ROW_H) - NS(6);
        {
            HBRUSH b = CreateSolidBrush(RGB(255, 253, 224));
            FillRect(hdc, &rr, b);
            DeleteObject(b);
        }
        g_hbNoteRow[i] = rr;
        if (confirm) {
            WCHAR wq[64];
            int nq = MultiByteToWideChar(CP_UTF8, 0, S_NOTE_CONFIRM_DEL, -1, wq, 63);
            if (nq > 0) nq--;
            SetTextColor(hdc, RGB(178, 40, 30));
            TextOutW(hdc, rr.left + NS(10), rr.top + NS(8), wq, nq);
            g_hbNoteConfirmYes.left = rr.right - NS(104);
            g_hbNoteConfirmYes.right = rr.right - NS(58);
            g_hbNoteConfirmNo.left = rr.right - NS(52);
            g_hbNoteConfirmNo.right = rr.right - NS(6);
            g_hbNoteConfirmYes.top = g_hbNoteConfirmNo.top = rr.top + NS(5);
            g_hbNoteConfirmYes.bottom = g_hbNoteConfirmNo.bottom = rr.bottom - NS(5);
            note_draw_btn(hdc, &g_hbNoteConfirmYes, S_REM_YES, RGB(14, 26, 51), RGB(255, 255, 255));
            note_draw_btn(hdc, &g_hbNoteConfirmNo, S_REM_NO, RGB(120, 128, 110), RGB(255, 255, 255));
        } else {
            /* 摘要: 取首行 (UTF-8 安全截断, 越界半个多字节序列不影响显示) */
            const char *p = g_notes[i].text;
            int ns = 0;
            while (*p && *p != '\n') p++;
            ns = (int)(p - g_notes[i].text);
            if (ns > 250) ns = 250;
            {
                char first[256];
                int k;
                for (k = 0; k < ns; k++) first[k] = g_notes[i].text[k];
                first[ns] = 0;
                ns = MultiByteToWideChar(CP_UTF8, 0, first, -1, wsum, NOTE_TEXT_MAX - 1);
                if (ns > 0) ns--;
                else ns = 0;
                wsum[ns] = 0;
            }
            of = (HFONT)SelectObject(hdc, g_noteFont);
            SetTextColor(hdc, RGB(74, 60, 12));
            note_draw_clip(hdc, wsum, rr.left + NS(10), rr.top + NS(8),
                           (rr.right - rr.left) - NS(60));
            SelectObject(hdc, of);
            /* 行内删除 ×: 两条深红短斜线 */
            g_hbNoteDel[i].left = rr.right - NS(36);
            g_hbNoteDel[i].right = rr.right - NS(8);
            g_hbNoteDel[i].top = rr.top + NS(4);
            g_hbNoteDel[i].bottom = rr.bottom - NS(4);
            {
                HPEN dp = CreatePen(PS_SOLID, 2, RGB(178, 60, 46));
                HPEN od = (HPEN)SelectObject(hdc, dp);
                int cx = (g_hbNoteDel[i].left + g_hbNoteDel[i].right) / 2;
                int cy = (g_hbNoteDel[i].top + g_hbNoteDel[i].bottom) / 2;
                MoveToEx(hdc, cx - NS(5), cy - NS(5), NULL);
                LineTo(hdc, cx + NS(5), cy + NS(5));
                MoveToEx(hdc, cx + NS(5), cy - NS(5), NULL);
                LineTo(hdc, cx - NS(5), cy + NS(5));
                SelectObject(hdc, od);
                DeleteObject(dp);
            }
        }
        rowY += NS(NOTE_ROW_H);
    }
    /* 底部新建 */
    btnY = h - NS(42);
    g_hbNoteNew.left = w / 2 - NS(44);
    g_hbNoteNew.right = w / 2 + NS(44);
    g_hbNoteNew.top = btnY;
    g_hbNoteNew.bottom = btnY + NS(28);
    note_draw_btn(hdc, &g_hbNoteNew, S_NOTE_NEW, RGB(14, 26, 51), RGB(255, 255, 255));
    SelectObject(hdc, of);
}

static void note_close_pos(HWND hwnd)
{
    RECT wr;

    if (GetWindowRect(hwnd, &wr)) {
        g_noteX = wr.left;
        g_noteY = wr.top;
    }
}

static LRESULT CALLBACK note_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    int x;
    int y;
    int i;
    POINT cp;
    RECT wr;

    switch (msg) {
    case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc;
            hdc = BeginPaint(hwnd, &ps);
            note_paint(hwnd, hdc);
            EndPaint(hwnd, &ps);
        }
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_CTLCOLOREDIT:      /* EDIT 底色与纸同色, 看起来是直接写在便签上 */
        SetBkColor((HDC)wp, note_paper_rgb());
        SetTextColor((HDC)wp, RGB(74, 60, 12));
        return (LRESULT)g_notePaperBrush;

    case WM_LBUTTONDOWN:
        x = LP_X(lp);
        y = LP_Y(lp);
        GetClientRect(hwnd, &wr);
        if (x > wr.right - NS(44) && y < NS(NOTE_TITLE_H)) {   /* × 区域 */
            note_close_pos(hwnd);
            DestroyWindow(hwnd);
            return 0;
        }
        if (y < NS(NOTE_TITLE_H)) {                            /* 标题条按住拖 */
            GetCursorPos(&cp);
            GetWindowRect(hwnd, &wr);
            g_noteGrab.x = cp.x - wr.left;
            g_noteGrab.y = cp.y - wr.top;
            g_noteDrag = 1;
            SetCapture(hwnd);
            return 0;
        }
        if (g_noteView == 1) {                                 /* 编辑态: 保存/取消/删除 */
            if (note_hit(&g_hbNoteSave, x, y)) { note_commit(hwnd); return 0; }
            if (note_hit(&g_hbNoteCancel, x, y)) {
                if (g_noteEditIdx >= 0) note_delete(hwnd, g_noteEditIdx);
                else note_back_list(hwnd);
                return 0;
            }
            return 0;
        }
        if (g_noteConfirm >= 0 && g_noteConfirm < g_noteCount) {  /* 删除确认中 */
            int idx = g_noteConfirm;
            if (note_hit(&g_hbNoteConfirmYes, x, y)) {
                g_noteConfirm = -1;
                note_delete(hwnd, idx);
                return 0;
            }
            g_noteConfirm = -1;      /* 点别处一律当撤销 */
            InvalidateRect(hwnd, NULL, TRUE);
            return 0;
        }
        if (note_hit(&g_hbNoteNew, x, y)) {                    /* 新建 */
            note_begin_edit(hwnd, -1);
            return 0;
        }
        for (i = 0; i < g_noteCount; i++) {
            if (note_hit(&g_hbNoteDel[i], x, y)) {             /* 行内 ×: 先确认 */
                g_noteConfirm = i;
                InvalidateRect(hwnd, NULL, TRUE);
                return 0;
            }
            if (note_hit(&g_hbNoteRow[i], x, y)) {             /* 点行: 进编辑 */
                note_begin_edit(hwnd, i);
                return 0;
            }
        }
        return 0;

    case WM_MOUSEMOVE:
        if (g_noteDrag) {
            GetCursorPos(&cp);
            x = cp.x - g_noteGrab.x;
            y = cp.y - g_noteGrab.y;
            g_noteX = x;
            g_noteY = y;
            SetWindowPos(hwnd, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return 0;

    case WM_LBUTTONUP:
        if (g_noteDrag) {
            g_noteDrag = 0;
            ReleaseCapture();
            config_save();         /* 便笺位置要记住 */
        }
        return 0;

    case WM_DESTROY:
        note_close_pos(hwnd);
        config_save();
        if (g_noteFont) DeleteObject(g_noteFont);
        if (g_noteFontTitle) DeleteObject(g_noteFontTitle);
        g_noteFont = NULL;
        g_noteFontTitle = NULL;
        g_noteWnd = NULL;
        g_noteEdit = NULL;
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

static void note_open(void)
{
    WNDCLASSA wc;
    int w, h, x, y, vx, vy, vw, vh;

    if (g_noteWnd) {               /* 已开着就顶上来 */
        SetWindowPos(g_noteWnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        return;
    }
    if (!g_notePaperBrush) {
        g_notePaperBrush = CreateSolidBrush(note_paper_rgb());
        g_noteTitleBrush = CreateSolidBrush(RGB(14, 26, 51));
    }

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = note_proc;
    wc.hInstance = g_inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "ZetaPetNoteWindow";
    RegisterClassA(&wc);           /* 重复注册无害 */

    w = NS(NOTE_W);
    h = NS(240);                   /* 初始高, 随后 relayout 按内容自适应 */
    if (g_noteX != -99999 && g_noteY != -99999) {
        x = g_noteX;
        y = g_noteY;
    } else {
        x = g_winX + g_winW + NS(16);      /* 首次: 挨着宠物右侧 */
        y = g_winY;
    }
    if (!work_rect_at(x + w / 2, y + h / 2, &vx, &vy, &vw, &vh)) get_virtual_rect(&vx, &vy, &vw, &vh);
    if (x + w > vx + vw) x = vx + vw - w;
    if (x < vx) x = vx;
    if (y + h > vy + vh) y = vy + vh - h;
    if (y < vy) y = vy;

    g_noteWnd = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                                "ZetaPetNoteWindow", "", WS_POPUP,
                                x, y, w, h, NULL, NULL, g_inst, NULL);
    if (!g_noteWnd) return;
    if (!g_noteFont) {
        g_noteFont = CreateFontW(-NS(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                 DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
        g_noteFontTitle = CreateFontW(-NS(15), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                      DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
    }
    g_noteEdit = CreateWindowExW(0, L"EDIT", L"",
                                 WS_CHILD | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | ES_LEFT,
                                 NS(12), NS(NOTE_TITLE_H + 8), w - NS(24), NS(NOTE_EDIT_H),
                                 g_noteWnd, (HMENU)(INT_PTR)IDC_NOTE_EDIT, g_inst, NULL);
    if (g_noteEdit) SendMessageW(g_noteEdit, WM_SETFONT, (WPARAM)g_noteFont, TRUE);
    g_noteView = 0;
    g_noteEditIdx = -1;
    g_noteConfirm = -1;
    notes_load();
    note_relayout(g_noteWnd);
    ShowWindow(g_noteWnd, SW_SHOW);
    SetForegroundWindow(g_noteWnd);
    show_bubble(S_FB_NOTE_OPEN);
    dbg_log("note opened");
}

#define EM_REM_GETSEL 0x00B0
#define EM_REM_SETSEL 0x00B1
#define EM_REM_CHARFROMPOS 0x00D7

/* 双击日期/时间框时, 把光标所在的那一段(年/月/日 或 时/分/秒)整段选中;
   之后上下键只动这一段, 不用整串重打 */
static int rem_digit_span(const char *s, int caret, int *ps, int *pt)
{
    int a;
    int b;
    int n;

    n = lstrlenA(s);
    if (caret < 0) caret = 0;
    if (caret > n) caret = n;
    a = caret;
    b = caret;
    while (a > 0 && s[a - 1] >= '0' && s[a - 1] <= '9') a--;
    while (b < n && s[b] >= '0' && s[b] <= '9') b++;
    if (b <= a) return 0;
    *ps = a;
    *pt = b;
    return 1;
}

static int rem_seg_index(const char *s, int pos)
{
    int i;
    int n;

    n = 0;
    for (i = 0; i < pos && s[i]; i++) {
        if (s[i] < '0' || s[i] > '9') n++;
    }
    return n;
}

/* kind: 1 日期(年/月/日), 2 时间(时/分/秒) */
static void rem_step_segment(HWND e, int kind, int dir)
{
    char buf[64];
    char nb[96];
    char seg[8];
    int sel;
    int s;
    int t;
    int a;
    int b;
    int i;
    int k;
    int v;
    int w;
    int lo;
    int hi;

    GetWindowTextA(e, buf, sizeof(buf));
    sel = (int)SendMessageA(e, EM_REM_GETSEL, 0, 0);
    s = (int)LOWORD(sel);
    t = (int)HIWORD(sel);
    if (t <= s) {
        if (!rem_digit_span(buf, s, &a, &b) && !rem_digit_span(buf, (s > 0 ? s - 1 : 0), &a, &b)) return;
        s = a;
        t = b;
        SendMessageA(e, EM_REM_SETSEL, s, t);
    }
    w = t - s;
    if (w <= 0 || w > 4) return;
    v = 0;
    for (i = s; i < t; i++) {
        if (buf[i] < '0' || buf[i] > '9') return;
        v = v * 10 + (buf[i] - '0');
    }
    lo = 0;
    hi = 9999;
    i = rem_seg_index(buf, s);
    if (kind == 1) {
        if (i == 0) { lo = 2000; hi = 2100; }
        else if (i == 1) { lo = 1; hi = 12; }
        else { lo = 1; hi = 31; }
    } else {
        if (i == 0) { lo = 0; hi = 23; }
        else { lo = 0; hi = 59; }
    }
    v += dir;
    if (v > hi) v = lo;
    if (v < lo) v = hi;
    sprintf(seg, "%d", v);
    while (lstrlenA(seg) < w) {
        for (i = lstrlenA(seg); i >= 0; i--) seg[i + 1] = seg[i];
        seg[0] = '0';
    }
    k = 0;
    /* 防御: 段最长 4 字符, 超出 nb 容量的输入直接放弃（正常被 EM_SETLIMITTEXT 挡住） */
    if (s + 4 + lstrlenA(buf + t) >= (int)sizeof(nb) - 1) return;
    for (i = 0; i < s; i++) nb[k++] = buf[i];
    for (i = 0; seg[i]; i++) nb[k++] = seg[i];
    for (i = t; buf[i]; i++) nb[k++] = buf[i];
    nb[k] = 0;
    SetWindowTextA(e, nb);
    SendMessageA(e, EM_REM_SETSEL, s, s + w);
}

static LRESULT CALLBACK rem_edit_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    WNDPROC orig;
    int kind;

    orig = (WNDPROC)GetPropA(hwnd, "remOrig");
    kind = (int)(INT_PTR)GetPropA(hwnd, "remKind");
    if (kind > 0) {
        if (msg == WM_LBUTTONDBLCLK) {
            POINT pt;
            char buf[64];
            int caret;
            int a;
            int b;
            pt.x = LP_X(lp);
            pt.y = LP_Y(lp);
            GetWindowTextA(hwnd, buf, sizeof(buf));
            caret = (int)SendMessageA(hwnd, EM_REM_CHARFROMPOS, 0, (LPARAM)&pt);
            if (caret >= 0 && rem_digit_span(buf, caret, &a, &b)) {
                SendMessageA(hwnd, EM_REM_SETSEL, a, b);
                return 0;
            }
        } else if (msg == WM_KEYDOWN && (wp == VK_UP || wp == VK_DOWN)) {
            rem_step_segment(hwnd, kind, (wp == VK_UP) ? 1 : -1);
            return 0;
        }
    }
    return CallWindowProcA(orig, hwnd, msg, wp, lp);
}

static HWND rem_make_edit(HWND parent, int id, int lx, int ly, int lw, int lh, const char *cue, int kind)
{
    HWND e;
    e = CreateWindowExW(0, L"EDIT", L"",
                        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL | ES_LEFT,
                        RS(lx), RS(ly), RS(lw), RS(lh),
                        parent, (HMENU)(INT_PTR)id, g_inst, NULL);
    if (!e) return NULL;
    SendMessageW(e, WM_SETFONT, (WPARAM)g_remFont, TRUE);
    /* 限长: 日期/时间 19 字符, 内容 REM_TEXT_MAX 个字符, 防止下游栈缓冲被撑爆 */
    SendMessageA(e, 0x1505, 0, (kind > 0) ? 19 : REM_TEXT_MAX);   /* EM_SETLIMITTEXT */
    if (cue && cue[0]) SendMessageW(e, 0x1501, TRUE, (LPARAM)wide(cue));   /* EM_SETCUEBANNER */
    if (kind > 0) {                       /* 日期/时间框才做分段选择 */
        SetPropA(e, "remKind", (HANDLE)(INT_PTR)kind);
        /* x86_64 下 GWL_WNDPROC 不存在（头文件按规范移除），统一用 GWLP_WNDPROC */
        SetPropA(e, "remOrig", (HANDLE)(void *)(INT_PTR)SetWindowLongPtrA(e, GWLP_WNDPROC, (INT_PTR)rem_edit_proc));
    }
    return e;
}

/* ---------------- 快捷管理面板 ----------------
   自绘窗口: 每行 图标 + 显示名 + 分类 + [↑][↓][×], 底部 [打开 apps.ini][完成].
   增: 把 exe / lnk 拖到这个窗口(或宠物身上)即可; 删/调序: 行内按钮;
   改名 / 改分类: 点"打开 apps.ini" 手改, 回来点一下面板就会重新载入. */

#define QP_W 500
#define QP_ROW_H 42
#define QP_HEAD 46
#define QP_FOOT 82
#define QP_PAD 12
#define QS(v) ((int)((float)(v) * g_qpS + 0.5f))

static HWND g_qpWnd = NULL;
static float g_qpS = 1.0f;
static HFONT g_qpFont = NULL;
static HFONT g_qpFontTitle = NULL;
static HitBox g_qpUp[CUST_MAX];
static HitBox g_qpDown[CUST_MAX];
static HitBox g_qpDel[CUST_MAX];
static HitBox g_qpOpen;
static HitBox g_qpDone;
static HICON g_qpIco[CUST_MAX];
static char g_qpIcoKey[CUST_MAX][64];
static int g_qpCurH = 0;

static void quick_panel_open(void);

static void qp_draw_btn(HDC hdc, HitBox *b, const char *label, int hot, HFONT font)
{
    panel_draw_btn(hdc, b, label, QS(8),
                   hot ? RGB(228, 240, 255) : RGB(244, 248, 253),
                   hot ? RGB(150, 195, 255) : RGB(214, 228, 245),
                   RGB(30, 60, 110),
                   font);
}

/* 图标按 target 缓存: 面板每次重绘都不该再走一遍 SHGetFileInfo */
static void qpi_refresh(void)
{
    int i;

    for (i = 0; i < CUST_MAX; i++) {
        if (i >= g_custCount) {
            if (g_qpIco[i]) { DestroyIcon(g_qpIco[i]); g_qpIco[i] = NULL; }
            g_qpIcoKey[i][0] = 0;
            continue;
        }
        if (g_qpIco[i] && lstrcmpiA(g_qpIcoKey[i], g_cust[i].target) == 0) continue;
        if (g_qpIco[i]) { DestroyIcon(g_qpIco[i]); g_qpIco[i] = NULL; }
        lstrcpynA(g_qpIcoKey[i], g_cust[i].target, 64);
        g_qpIco[i] = icon_for_target(g_cust[i].target);
    }
}

static void qp_layout(void)
{
    int i;
    int w;
    int y;
    int hh;

    g_qpS = g_uiScale;
    if (g_qpS < 0.9f) g_qpS = 0.9f;
    w = QS(QP_W);
    hh = QS(QP_HEAD) + (g_custCount > 0 ? g_custCount * QS(QP_ROW_H) : QS(52)) + QS(QP_FOOT);
    g_qpCurH = hh;
    for (i = 0; i < g_custCount; i++) {
        y = QS(QP_HEAD) + i * QS(QP_ROW_H) + QS(9);
        g_qpDel[i].w = QS(26);
        g_qpDel[i].h = QS(24);
        g_qpDel[i].x = w - QS(QP_PAD) - g_qpDel[i].w;
        g_qpDel[i].y = y;
        g_qpDown[i].w = QS(26);
        g_qpDown[i].h = QS(24);
        g_qpDown[i].x = g_qpDel[i].x - QS(4) - g_qpDown[i].w;
        g_qpDown[i].y = y;
        g_qpUp[i].w = QS(26);
        g_qpUp[i].h = QS(24);
        g_qpUp[i].x = g_qpDown[i].x - QS(4) - g_qpUp[i].w;
        g_qpUp[i].y = y;
    }
    g_qpDone.w = QS(88);
    g_qpDone.h = QS(30);
    g_qpDone.x = w - QS(QP_PAD) - g_qpDone.w;
    g_qpDone.y = hh - QS(QP_FOOT) + QS(40);
    g_qpOpen.w = QS(126);
    g_qpOpen.h = QS(30);
    g_qpOpen.x = g_qpDone.x - QS(8) - g_qpOpen.w;
    g_qpOpen.y = g_qpDone.y;
}

static void qp_paint(HWND hwnd, HDC hdc)
{
    RECT rc;
    RECT r;
    HBRUSH br;
    HPEN pen;
    HGDIOBJ ob;
    HGDIOBJ op;
    int i;
    int y;
    int tx;
    int btnL;

    GetClientRect(hwnd, &rc);
    br = CreateSolidBrush(RGB(250, 252, 255));
    pen = CreatePen(PS_SOLID, 1, RGB(207, 226, 255));
    ob = SelectObject(hdc, br);
    op = SelectObject(hdc, pen);
    RoundRect(hdc, 0, 0, rc.right, rc.bottom, QS(18), QS(18));
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pen);

    SetBkMode(hdc, TRANSPARENT);

    SelectObject(hdc, g_qpFontTitle);
    SetTextColor(hdc, RGB(22, 35, 58));
    r.left = QS(QP_PAD);
    r.top = QS(12);
    r.right = rc.right - QS(QP_PAD);
    r.bottom = QS(36);
    DrawTextW(hdc, wide(S_QP_TITLE), -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, g_qpFont);
    SetTextColor(hdc, RGB(120, 140, 170));
    r.right = rc.right - QS(QP_PAD);
    DrawTextW(hdc, wide(S_QP_HINT), -1, &r, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    if (g_custCount <= 0) {
        r.left = QS(QP_PAD);
        r.top = QS(QP_HEAD);
        r.right = rc.right - QS(QP_PAD);
        r.bottom = QS(QP_HEAD) + QS(52);
        SetTextColor(hdc, RGB(150, 168, 192));
        DrawTextW(hdc, wide(S_QP_EMPTY), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    /* 行 */
    for (i = 0; i < g_custCount; i++) {
        y = QS(QP_HEAD) + i * QS(QP_ROW_H);
        pen = CreatePen(PS_SOLID, 1, RGB(234, 241, 250));
        op = SelectObject(hdc, pen);
        MoveToEx(hdc, QS(QP_PAD), y, NULL);
        LineTo(hdc, rc.right - QS(QP_PAD), y);
        SelectObject(hdc, op);
        DeleteObject(pen);

        if (i < CUST_MAX && g_qpIco[i]) {
            DrawIconEx(hdc, QS(QP_PAD), y + QS(13), g_qpIco[i], QS(16), QS(16), 0, NULL, 0x0003);
        }
        tx = QS(QP_PAD) + QS(24);
        btnL = g_qpUp[i].x;
        SelectObject(hdc, g_qpFont);
        SetTextColor(hdc, RGB(22, 35, 58));
        r.left = tx;
        r.top = y + QS(9);
        r.right = btnL - QS(150);
        r.bottom = y + QS(33);
        if (r.right < r.left + QS(20)) r.right = r.left + QS(20);
        DrawTextW(hdc, wide(g_cust[i].label), -1, &r,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        SetTextColor(hdc, RGB(130, 150, 178));
        r.left = btnL - QS(146);
        r.right = btnL - QS(8);
        if (r.left < tx + QS(24)) r.left = tx + QS(24);
        DrawTextW(hdc, wide(g_cust[i].grp[0] ? g_cust[i].grp : S_GRP_OTHER), -1, &r,
                  DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        qp_draw_btn(hdc, &g_qpUp[i], S_QP_UP, 0, g_qpFont);
        qp_draw_btn(hdc, &g_qpDown[i], S_QP_DOWN, 0, g_qpFont);
        qp_draw_btn(hdc, &g_qpDel[i], S_QP_DEL, 0, g_qpFont);
    }

    /* 底部 */
    SelectObject(hdc, g_qpFont);
    SetTextColor(hdc, RGB(140, 158, 182));
    r.left = QS(QP_PAD);
    r.top = g_qpCurH - QS(QP_FOOT) + QS(8);
    r.right = rc.right - QS(QP_PAD);
    r.bottom = g_qpCurH - QS(QP_FOOT) + QS(30);
    DrawTextW(hdc, wide(S_QP_EDIT), -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    qp_draw_btn(hdc, &g_qpOpen, S_QP_OPENINI, 0, g_qpFont);
    qp_draw_btn(hdc, &g_qpDone, S_QP_DONE, 0, g_qpFont);
}

static int qp_hit(int x, int y, int *row, int *what)
{
    int i;

    if (x >= g_qpDone.x && x < g_qpDone.x + g_qpDone.w &&
        y >= g_qpDone.y && y < g_qpDone.y + g_qpDone.h) { *what = 0; return 1; }
    if (x >= g_qpOpen.x && x < g_qpOpen.x + g_qpOpen.w &&
        y >= g_qpOpen.y && y < g_qpOpen.y + g_qpOpen.h) { *what = 1; return 1; }
    for (i = 0; i < g_custCount; i++) {
        if (x >= g_qpDel[i].x && x < g_qpDel[i].x + g_qpDel[i].w &&
            y >= g_qpDel[i].y && y < g_qpDel[i].y + g_qpDel[i].h) { *row = i; *what = 2; return 1; }
        if (x >= g_qpUp[i].x && x < g_qpUp[i].x + g_qpUp[i].w &&
            y >= g_qpUp[i].y && y < g_qpUp[i].y + g_qpUp[i].h) { *row = i; *what = 3; return 1; }
        if (x >= g_qpDown[i].x && x < g_qpDown[i].x + g_qpDown[i].w &&
            y >= g_qpDown[i].y && y < g_qpDown[i].y + g_qpDown[i].h) { *row = i; *what = 4; return 1; }
    }
    return 0;
}

/* 行数变了要跟着改窗口高度与圆角 region */
static void qp_apply_h(void)
{
    int w;

    if (!g_qpWnd) return;
    w = QS(QP_W);
    SetWindowPos(g_qpWnd, NULL, 0, 0, w, g_qpCurH,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    rem_set_region(g_qpWnd, w, g_qpCurH);
}

static void qp_reload(void)
{
    apps_load();
    qpi_refresh();
    qp_layout();
    qp_apply_h();
    if (g_qpWnd) InvalidateRect(g_qpWnd, NULL, FALSE);
}

static LRESULT CALLBACK qp_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc;
            hdc = BeginPaint(hwnd, &ps);
            qp_paint(hwnd, hdc);
            EndPaint(hwnd, &ps);
        }
        return 0;

    case WM_DROPFILES:
        if (drop_add_files((void *)wp, NULL, 0) > 0) {
            qp_reload();
        } else {
            show_bubble(S_FB_APP_FAIL);
        }
        DragFinish((void *)wp);
        return 0;

    case WM_ACTIVATE:
        if (LOWORD(wp) != 0) {
            /* 从记事本改完 ini 回来: 重新载入一遍 */
            qp_reload();
        }
        return 0;

    case WM_LBUTTONUP:
        {
            int row;
            int what;

            row = -1;
            what = -1;
            if (!qp_hit((int)LP_X(lp), (int)LP_Y(lp), &row, &what)) return 0;
            if (what == 2 && row >= 0) {
                cust_remove(row);
                qp_reload();
            } else if (what == 3 && row > 0) {
                cust_swap(row, row - 1);
                qp_reload();
            } else if (what == 4 && row >= 0 && row + 1 < g_custCount) {
                cust_swap(row, row + 1);
                qp_reload();
            } else if (what == 1) {
                ShellExecuteA(NULL, "open", "notepad.exe", g_appsPath, NULL, SW_SHOWNORMAL);
            } else if (what == 0) {
                ShowWindow(hwnd, SW_HIDE);
                g_qpWnd = NULL;
                DestroyWindow(hwnd);
            }
        }
        return 0;

    case WM_DESTROY:
        g_qpWnd = NULL;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void quick_panel_open(void)
{
    WNDCLASSEXW wc;
    int vx;
    int vy;
    int vw;
    int vh;
    int x;
    int y;
    int w;

    if (g_qpWnd) {
        SetForegroundWindow(g_qpWnd);
        qp_reload();
        return;
    }

    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = qp_proc;
    wc.hInstance = g_inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = L"ZetaPetQuickPanel";
    RegisterClassExW(&wc);

    qp_layout();
    w = QS(QP_W);
    if (!work_rect_at(g_winX, g_winY, &vx, &vy, &vw, &vh)) get_virtual_rect(&vx, &vy, &vw, &vh);
    x = vx + (vw - w) / 2;
    y = vy + (vh - g_qpCurH) / 2;
    if (x < vx) x = vx;
    if (y < vy) y = vy;
    if (y + g_qpCurH > vy + vh) y = vy + vh - g_qpCurH;
    if (y < vy) y = vy;

    g_qpWnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                              L"ZetaPetQuickPanel", L"ZetaPetQuick", WS_POPUP,
                              x, y, w, g_qpCurH, NULL, NULL, g_inst, NULL);
    if (!g_qpWnd) {
        dbg_log("quick panel: window failed");
        return;
    }

    if (!g_qpFont) {
        g_qpFont = CreateFontW(-QS(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                               DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
    }
    if (!g_qpFontTitle) {
        g_qpFontTitle = CreateFontW(-QS(16), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
                                    OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                    DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
    }

    qpi_refresh();
    qp_layout();
    rem_set_region(g_qpWnd, w, g_qpCurH);
    DragAcceptFiles(g_qpWnd, TRUE);
    ShowWindow(g_qpWnd, SW_SHOW);
    SetForegroundWindow(g_qpWnd);
    dbg_log("quick panel opened");
}


/* ---------------- 小游戏 ----------------
   右键「小游戏」开一个独立的自绘窗口。角色就是当前配色那只浮空机, 但这里用 GDI
   重画一个小号版: 一块 HDC 上再叠 GDI+ 画布, 裁剪和 alpha 都不受控, 而且这个尺寸
   用不上那套渐变。
   每款游戏只有「一张表 + 一次点击 -> 一次变化」, 没有动画帧, 重绘走 InvalidateRect。 */

#define GW_W0 440             /* 窗口/棋盘逻辑宽默认值; 扫雷高级版要更宽 */
#define GB_W0 304             /* 棋盘逻辑宽; 高 = 行数 × (宽/列数) */
#define GB_Y 78
#define GW_BTN_H 34
#define PIPE_MAX 128          /* 接水管最大盘面 10×10 */
#define PIPE_COUNT 6          /* 6 关 */
#define MINE_MAX 480          /* 扫雷 30×16 = 480 格 (Windows 高级版) */
#define SOKO_LV_COUNT 8
#define SOKO_MAX 110          /* 推箱子最大盘面 10×11 */
#define GS(v) ((int)((float)(v) * g_gameS + 0.5f))

#define GAME_2048 1
#define GAME_PUZ 2
#define GAME_SOKO 3
#define GAME_PIPE 4
#define GAME_MEMO 5
#define GAME_MINE 6
#define GAME_MATCH 7
#define GAME_TETRIS 8
#define GAME_LINK 9
#define GAME_RUSH 10
#define GAME_SUDOKU 11
#define GAME_COUNT 11
#define GT_MEMO 1
#define GT_PIPE 2
#define GT_PIPE_MS 140         /* 转动一格用多久 */
#define GT_MT 3                /* 三消落地动画 */
#define GT_MT_MS 16
/* ---- 动画 ticker ----
   SetTimer 的 WM_TIMER 属于"可合并定时器", Win10 允许往后滑最多约 15.6ms:
   请求 16ms 实际落在 16/31 交替, 看起来就是"一跳一跳". 改用 winmm 的多媒体定时器
   (1ms 分辨率, 不参与合并), 回调线程只 PostMessage, 界面照旧在 UI 线程画. */
static UINT g_gTkId = 0;
static HWND g_gTkWnd = NULL;
static int g_gTkKind = 0;

static void gtk_stop(void)
{
    if (g_gTkId) {
        timeKillEvent(g_gTkId);
        g_gTkId = 0;
    }
    g_gTkWnd = NULL;
    g_gTkKind = 0;
}

static void CALLBACK gtk_cb(UINT id, UINT msg, DWORD_PTR user, DWORD_PTR p1, DWORD_PTR p2)
{
    HWND h;
    h = g_gTkWnd;
    if (h) PostMessage(h, WM_APP + 8, 0, 0);
}

static void gtk_start(HWND h, int ms, int kind)
{
    gtk_stop();
    g_gTkWnd = h;
    g_gTkKind = kind;
    g_gTkId = timeSetEvent((UINT)ms, 1, gtk_cb, 0, TSE_TIME_PERIODIC);
}

static HWND g_gWnd = NULL;
/* 游戏面板开着的时候, 桌宠主窗口是 WS_EX_TOPMOST 的 660×837 layered 窗口,
   25fps 每帧清屏重画再整窗 UpdateLayeredWindow, DWM 还得把它和游戏窗口再叠一次.
   弱一点儿的核显上这一层就是"开局一两秒卡得要命"的主因 —— 玩的时候先把它停掉. */
static int g_petParked = 0;
static float g_gameS = 1.0f;
static int g_gVW = GW_W0;             /* 窗口逻辑宽: 扫雷 30 列要更宽 */
static int g_gBW = GB_W0;             /* 棋盘逻辑宽 */
static int g_gameKind = 0;
static HFONT g_gFont = NULL;
static HFONT g_gFontBig = NULL;
static HitBox g_gClose;
static HitBox g_gRestart;
static HitBox g_gNext;
static HitBox g_gSwap;
static HitBox g_gUndo;              /* 2048: 撤销一步 */
static HitBox g_gHelp;              /* 数独: 玩法说明 */
static int g_undoOk = 0;
static unsigned char g_b2Undo[16];
static int g_undoScore, g_undoMoves, g_undoWin;
static HitBox g_gPin;             /* 图层: 置顶 / 普通 */
static int g_gTopMost = 0;        /* 当前是否置顶; 默认不置顶, 方便被别的窗口盖住 */
static int g_gDragTitle = 0;
static int g_gHotId = 0;        /* 鼠标停在哪颗按钮上: 1 关 2 置顶 3 重开 4 下一关 5 换一款 */
static int g_gTracked = 0;
static HitBox g_gArrow[4];        /* 2048: 左 上 下 右 */
static int g_br = 4;
static int g_bc = 4;
static int g_cell = 76;
static int g_bx = 68;
static int g_by = 78;
static int g_gByExtra = 0;     /* 棋盘整体下移几 px: 挪车的围墙压在成绩行上, 让一点 */
static int g_gWin = 0;
static int g_gScore = 0;
static int g_gMoves = 0;
static int g_gDragX = 0;
static int g_gDragY = 0;
static int g_gDragging = 0;
static const char *g_gHint = "";
static unsigned char g_b2[16];    /* 2048: 存指数, 1 表示 2 */
static unsigned char g_tile[16];  /* 华容道: 1..15, 0 = 空格 */
static signed char g_map[SOKO_MAX];  /* 推箱子: 0 空 / 1 墙 / 2 目标 */
static signed char g_box[SOKO_MAX];  /* 推箱子: 1 = 箱子 */
static int g_px = 1;
static int g_py = 1;
static int g_sokoLv = 0;
static int g_gDragPX, g_gDragPY, g_gDragWX, g_gDragWY;
static unsigned char g_pipeBase[PIPE_MAX];  /* 接水管: 开口集合 bit0 上 1 右 2 下 3 左 */
static unsigned char g_pipeRot[PIPE_MAX];
static unsigned char g_pipeWet[PIPE_MAX];   /* 本次已通水的格 */
static int g_pipeLv = 0;
static int g_pipeAnimIdx = -1;         /* 正在转的那格, -1 表示没有 */
static unsigned g_pipeAnimT0 = 0;
static unsigned char g_memo[16];       /* 记忆翻牌: 1..8 各两张 */
static unsigned char g_memoUp[16];     /* 1 = 正面朝上 */
static unsigned char g_memoDone[16];
static int g_memoA = -1;
static int g_memoB = -1;
static unsigned char g_mine[MINE_MAX];      /* 扫雷: 1 = 雷 */
static unsigned char g_mineUp[MINE_MAX];
static unsigned char g_mineFlag[MINE_MAX];
static int g_mineR = 16;                    /* 高级版: 16 行 */
static int g_mineC = 30;                    /*          30 列 */
static int g_mineN = 99;                    /*          99 颗雷 */
static int g_mineFirst = 1;
static int g_mineOver = 0;
static int g_mineChordHold = 0;             /* 左右键快翻后吃掉两次抬起 */

static COLORREF g_c_back, g_c_panel, g_c_cell, g_c_text, g_c_sub, g_c_line;

static COLORREF cr_of(unsigned argb)
{
    return RGB((int)((argb >> 16) & 0xFFu), (int)((argb >> 8) & 0xFFu), (int)(argb & 0xFFu));
}

static void game_colors(void)
{
    const Skin *s = &SKINS[g_skin];
    g_c_back  = cr_of(mix_rgb(s->body, 0xFFFFFFFFu, 58));
    g_c_panel = cr_of(mix_rgb(s->body, 0xFFFFFFFFu, 26));
    g_c_cell  = cr_of(mix_rgb(s->body, s->outline, 26));
    g_c_text  = cr_of(s->visor);
    g_c_sub   = cr_of(mix_rgb(s->visor, s->body, 42));
    g_c_line  = cr_of(s->outline);
}

static void g_fill(HDC hdc, COLORREF c, int x, int y, int w, int h)
{
    HBRUSH br;
    RECT r;
    br = CreateSolidBrush(c);
    r.left = x; r.top = y; r.right = x + w; r.bottom = y + h;
    FillRect(hdc, &r, br);
    DeleteObject(br);
}

static void g_rr(HDC hdc, int x, int y, int w, int h, int rad, COLORREF fill, COLORREF edge)
{
    HBRUSH br;
    HPEN pen;
    HGDIOBJ ob;
    HGDIOBJ op;
    br = CreateSolidBrush(fill);
    pen = CreatePen(PS_SOLID, 1, edge);
    ob = SelectObject(hdc, br);
    op = SelectObject(hdc, pen);
    RoundRect(hdc, x, y, x + w, y + h, rad, rad);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pen);
}

static void g_txt(HDC hdc, const char *utf8, int x, int y, int w, int h,
                  HFONT f, COLORREF c, int flags)
{
    RECT r;
    r.left = x; r.top = y; r.right = x + w; r.bottom = y + h;
    SelectObject(hdc, f);
    SetTextColor(hdc, c);
    SetBkMode(hdc, TRANSPARENT);
    DrawTextW(hdc, wide(utf8), -1, &r, flags);
}

static int g_hit(const HitBox *b, int x, int y)
{
    return x >= b->x && y >= b->y && x < b->x + b->w && y < b->y + b->h;
}

/* 底部区固定占: 棋盘下 16 留白 + 状态行 26 + 按钮 GW_BTN_H + 底边 12.
   窗口高度和 footer 布局共用这套常量 —— 原来两边各算各的, 缩放一变就对不上, 底边被切. */
static int game_win_h(void)
{
    return g_by + g_br * g_cell + GS(100);
}

/* 状态行贴着按钮行上沿 */
static int game_status_y(void)
{
    return game_win_h() - GS(GW_BTN_H) - GS(12) - GS(26);
}

/* 带关卡的三款游戏(推箱子/接水管/三消)共用这几个小查询 */
static int game_has_lv(void);
static int game_cur_lv(void);
static int game_lv_count(void);
static void game_go_lv(int lv);

static int game_can_next(void)
{
    return game_lv_count() > 0 && game_cur_lv() + 1 < game_lv_count();
}

static void game_layout(void)
{
    int i;
    int statusY;
    int hasNext;

    g_gameS = g_uiScale;
    if (g_gameS < 0.9f) g_gameS = 0.9f;
    /* 窗口逻辑高约 840: 屏幕 768 或 125%/150% 缩放时它会比屏幕还高,
       DWM 合成一块越界的大窗口是纯亏 —— 按工作区高度压回来 */
    {
        int vx2;
        int vy2;
        int vw2;
        int vh2;
        float lim;
        get_virtual_rect(&vx2, &vy2, &vw2, &vh2);
        if (vh2 > 200) {
            lim = (float)(vh2 - 40) / 820.0f;
            if (lim < g_gameS) g_gameS = lim;
            if (g_gameS < 0.62f) g_gameS = 0.62f;
        }
    }
    g_bx = GS(g_gVW - g_gBW) / 2;
    g_by = GS(GB_Y + g_gByExtra);
    g_cell = GS(g_gBW) / g_bc;
    statusY = game_status_y();

    g_gClose.x = GS(g_gVW - 52);
    g_gClose.y = GS(10);
    g_gClose.w = GS(44);
    g_gClose.h = GS(30);
    g_gPin.x = GS(g_gVW - 100);
    g_gPin.y = GS(10);
    g_gPin.w = GS(44);
    g_gPin.h = GS(30);

    /* 三颗按钮正好占满棋盘宽: 96 + 8 + 96 + 8 + 96 = 304 */
    hasNext = game_can_next();
    g_gRestart.x = g_bx;
    g_gRestart.y = game_win_h() - GS(GW_BTN_H) - GS(12);
    g_gRestart.w = GS(96);
    g_gRestart.h = GS(GW_BTN_H);
    g_gNext.x = g_bx + GS(104);
    g_gNext.y = g_gRestart.y;
    g_gNext.w = hasNext ? GS(96) : 0;
    g_gNext.h = hasNext ? GS(GW_BTN_H) : 0;
    g_gSwap.x = g_bx + (hasNext ? GS(208) : GS(104));
    g_gSwap.y = g_gRestart.y;
    g_gSwap.w = GS(96);
    g_gSwap.h = GS(GW_BTN_H);
    if (g_gameKind == GAME_2048) {      /* 撤销挤在重开旁边, 换一款顺延 */
        g_gUndo.x = g_bx + GS(104);
        g_gUndo.y = g_gRestart.y;
        g_gUndo.w = GS(96);
        g_gUndo.h = GS(GW_BTN_H);
        g_gSwap.x = g_bx + GS(208);
    } else {
        g_gUndo.w = 0;
        g_gUndo.h = 0;
    }

    if (g_gameKind == GAME_SUDOKU) {
        g_gHelp.x = g_gPin.x - GS(46);
        g_gHelp.y = GS(10);
        g_gHelp.w = GS(30);
        g_gHelp.h = GS(30);
    } else {
        g_gHelp.w = 0;
        g_gHelp.h = 0;
    }

    for (i = 0; i < 4; i++) {
        g_gArrow[i].w = GS(27);
        g_gArrow[i].h = GS(24);
        g_gArrow[i].x = GS(g_gVW - 18) - (4 - i) * (GS(27) + GS(4));
        g_gArrow[i].y = statusY - GS(1);
    }
}


/* ---- 宝石三消: 8×8 六色几何宝石, 无图片资源 ----
   输入不锁: 逻辑一算到底(消/塌/补/连锁全在内存里做完), 动画只负责"看起来在掉",
   所以随时点随时响应; 手快时就是一路连着掉, 连击的爽感就来自这里 */
#define MT_N 8
#define MT_K 64
#define MT_COL 6
#define MT_ANIM_MS 190         /* 一波落地画多久 */
#define MT_POP_MS 620          /* 分数飘字活多久 */
#define MT_LV_COUNT 8
#define MT_INF      MT_LV_COUNT   /* 表外的第 9 个槽: 无限刷分 */          /* 8 关 */
#define MT_FX_MS 340           /* 一次爆炸特效画多久 */
#define MT_FX_MAX 10           /* 同时最多几条 */
#define MT_SWAP_MS 90          /* 两格滑过去换位画多久 */
#define MT_BAD_MS 80           /* 换了没用: 滑回原位 */
#define MT_DIE_MS 240          /* 一颗宝石碎掉画多久 */
/* 道具(神像)种类: 1 炸弹 2 闪电 3 火焰 4 彩虹 5 时钟 */


static unsigned char g_mt[MT_K];
static unsigned char g_mtMark[MT_K];
static unsigned char g_mtDrop[MT_K];
static int g_mtSel = -1;
static int g_mtAnimT = 0;
static int g_mtPopT = 0;
static char g_mtPop[24];
static int g_mtBest = 0;

/* 六色: 红 橙 黄 绿 蓝 紫. 除了颜色还各有形状, 分不清色也能靠形状认 */
static const unsigned int MT_C[MT_COL] = {
    0xE2574Cu, 0xEF9E38u, 0xEFCB3Cu, 0x53BB6Au, 0x4790D6u, 0x9F66D2u
};

static int mt_rand(void)
{
    return rand() % MT_COL + 1;
}

/* 8 关: 目标色 + 要收集多少 + 步数预算 */
typedef struct { int col; int need; int moves; } MtLv;
static const MtLv MT_LV[MT_LV_COUNT] = {
    { 1, 10, 26 },
    { 3, 14, 26 },
    { 5, 16, 28 },
    { 2, 17, 28 },
    { 4, 17, 29 },
    { 6, 19, 30 },
    { 1, 22, 30 },
    { 3, 24, 33 }
};

static int g_mtLv = 0;
static unsigned char g_mtMarkH[MT_K];
static unsigned char g_mtMarkV[MT_K];
static int g_mtPow[MT_K];            /* 0 普通 1 炸弹 2 闪电 */
static int g_mtGot[MT_COL];          /* 本关各色已收集 */
static int g_mtNeed = 10;
static int g_mtTarget = 1;
static int g_mtMaxMoves = 26;
static int g_mtOver = 0;             /* 步数用尽 */
static int g_mtLastA = -1;           /* 本次交换的两格, 生成道具时优先放这儿 */
static int g_mtLastB = -1;
static int g_mtArm = 0;              /* 按下未抬: 等拖动判定 */
static int g_mtArmR = -1;
static int g_mtArmC = -1;
static int g_mtArmDone = 0;          /* 本次拖动已经换过位 */
static unsigned char g_mtLenH[MT_K];   /* 每格所在横 run 的长度(判彩虹用) */
static unsigned char g_mtLenV[MT_K];
typedef struct { int r; int c; int type; int t; } MtFx;
typedef struct { int k; unsigned char col; int pow; int t; } MtDie;
static MtFx g_mtFx[MT_FX_MAX];
static int g_mtFxn = 0;
static MtDie g_mtDie[48];              /* 正在碎的宝石, 满了就顶掉最老的 */
static int g_mtDieN = 0;
static int g_mtSwapA = -1;             /* 正在滑动的两格 */
static int g_mtSwapB = -1;
static int g_mtSwapT = 0;
static int g_mtBadA = -1;              /* 换了没用, 滑回去 */
static int g_mtBadB = -1;
static int g_mtBadT = 0;
static int g_mtRunPos[8];
static int g_mtRunPow[8];
static int g_mtRunN = 0;

/* 图腾优先级: 蓝 > 紫 > 绿 > 白 > 红 > 黄 > 橙, 同格取最强 */
static int mt_pow_rank(int p)
{
    if (p == 4) return 6;          /* 蓝·守卫: 5x5 */
    if (p == 5) return 5;          /* 紫·礼物: 再送两枚 */
    if (p == 3) return 4;          /* 绿·丰收: 同色全收 */
    if (p == 2) return 3;          /* 白·变色: 改 6 颗 */
    if (p == 1) return 2;          /* 红·火焰: 一条轴 9 格 */
    if (p == 7) return 1;          /* 黄·财富 */
    if (p == 6) return 0;          /* 橙·时间 */
    return 0;
}

/* 登记一条特效: type 1 炸弹 2 闪电 3 火焰 4 彩虹 5 道具出生 6 时钟 */
static void mt_fx_add(int r, int c, int type)
{
    int i;
    int worst;
    int wk;

    if (g_mtFxn < MT_FX_MAX) {
        g_mtFx[g_mtFxn].r = r;
        g_mtFx[g_mtFxn].c = c;
        g_mtFx[g_mtFxn].type = type;
        g_mtFx[g_mtFxn].t = MT_FX_MS;
        g_mtFxn++;
        return;
    }
    worst = 0;
    wk = g_mtFx[0].t;
    for (i = 1; i < MT_FX_MAX; i++)
        if (g_mtFx[i].t < wk) { wk = g_mtFx[i].t; worst = i; }
    g_mtFx[worst].r = r;
    g_mtFx[worst].c = c;
    g_mtFx[worst].type = type;
    g_mtFx[worst].t = MT_FX_MS;
}

/* 扫全盘, 把能消的格子打进 g_mtMark, 顺带分开记横/竖(判断十字交叉用) */
static int mt_find_marks(void)
{
    int r;
    int c;
    int n;
    int col;
    int cnt;
    int any;
    int k;

    for (k = 0; k < MT_K; k++) {
        g_mtMark[k] = 0;
        g_mtMarkH[k] = 0;
        g_mtMarkV[k] = 0;
        g_mtLenH[k] = 0;
        g_mtLenV[k] = 0;
    }
    any = 0;
    for (r = 0; r < MT_N; r++) {
        c = 0;
        while (c < MT_N) {
            col = g_mt[r * MT_N + c];
            cnt = 0;
            while (c + cnt < MT_N && g_mt[r * MT_N + c + cnt] == col) cnt++;
            if (col && cnt >= 3) {
                for (n = 0; n < cnt; n++) {
                    g_mtMarkH[r * MT_N + c + n] = 1;
                    g_mtLenH[r * MT_N + c + n] = (unsigned char)cnt;
                }
                any += cnt;
            }
            c += (cnt > 0) ? cnt : 1;
        }
    }
    for (c = 0; c < MT_N; c++) {
        r = 0;
        while (r < MT_N) {
            col = g_mt[r * MT_N + c];
            cnt = 0;
            while (r + cnt < MT_N && g_mt[(r + cnt) * MT_N + c] == col) cnt++;
            if (col && cnt >= 3) {
                for (n = 0; n < cnt; n++) {
                    g_mtMarkV[(r + n) * MT_N + c] = 1;
                    g_mtLenV[(r + n) * MT_N + c] = (unsigned char)cnt;
                }
                any += cnt;
            }
            r += (cnt > 0) ? cnt : 1;
        }
    }
    for (k = 0; k < MT_K; k++)
        if (g_mtMarkH[k] || g_mtMarkV[k]) g_mtMark[k] = 1;
    return any;
}

/* 这一步还有没有得玩 */
static int mt_has_move(void)
{
    int r;
    int c;
    int a;
    int b;
    int t;
    int ok;
    int tt;

    for (r = 0; r < MT_N; r++)
        for (c = 0; c < MT_N; c++) {
            a = r * MT_N + c;
            if (c + 1 < MT_N) {
                b = a + 1;
                t = g_mt[a]; g_mt[a] = g_mt[b]; g_mt[b] = t;
                ok = (mt_find_marks() > 0);
                tt = g_mt[a]; g_mt[a] = g_mt[b]; g_mt[b] = tt;
                if (ok) return 1;
            }
            if (r + 1 < MT_N) {
                b = a + MT_N;
                t = g_mt[a]; g_mt[a] = g_mt[b]; g_mt[b] = t;
                ok = (mt_find_marks() > 0);
                tt = g_mt[a]; g_mt[a] = g_mt[b]; g_mt[b] = tt;
                if (ok) return 1;
            }
        }
    return 0;
}

/* 找出一个真能消的相邻对, 给自检/模拟用 */
static int mt_find_move(int *pa, int *pb)
{
    int r;
    int c;
    int a;
    int b;
    int t;
    int ok;
    int tt;

    for (r = 0; r < MT_N; r++)
        for (c = 0; c < MT_N; c++) {
            a = r * MT_N + c;
            if (c + 1 < MT_N) {
                b = a + 1;
                t = g_mt[a]; g_mt[a] = g_mt[b]; g_mt[b] = t;
                ok = (mt_find_marks() > 0);
                tt = g_mt[a]; g_mt[a] = g_mt[b]; g_mt[b] = tt;
                if (ok) { *pa = a; *pb = b; return 1; }
            }
            if (r + 1 < MT_N) {
                b = a + MT_N;
                t = g_mt[a]; g_mt[a] = g_mt[b]; g_mt[b] = t;
                ok = (mt_find_marks() > 0);
                tt = g_mt[a]; g_mt[a] = g_mt[b]; g_mt[b] = tt;
                if (ok) { *pa = a; *pb = b; return 1; }
            }
        }
    return 0;
}

/* 塌陷 + 补新, 顺手把每格"从上方掉下来几格"记进 g_mtDrop */
static void mt_gravity(void)
{
    int c;
    int r;
    int dst;
    int k;
    int d;

    for (k = 0; k < MT_K; k++) g_mtDrop[k] = 0;
    for (c = 0; c < MT_N; c++) {
        dst = MT_N - 1;
        for (r = MT_N - 1; r >= 0; r--) {
            k = r * MT_N + c;
            if (!g_mt[k]) continue;
            if (dst != r) {
                g_mt[dst * MT_N + c] = g_mt[k];
                g_mtPow[dst * MT_N + c] = g_mtPow[k];
                g_mt[k] = 0;
                g_mtPow[k] = 0;
                g_mtDrop[dst * MT_N + c] = (unsigned char)(dst - r);
            }
            dst--;
        }
        for (r = dst; r >= 0; r--) {
            d = (dst - r) + 1;
            if (d > 3) d = 3;
            g_mt[r * MT_N + c] = (unsigned char)mt_rand();
            g_mtPow[r * MT_N + c] = 0;
            g_mtDrop[r * MT_N + c] = (unsigned char)d;
        }
    }
}

/* 记一颗正在碎的宝石: 绘制时按剩余时间缩小 + 飞碎片 */
static void mt_die_add(int k, int col, int pow)
{
    if (g_mtDieN < 48) {
        g_mtDie[g_mtDieN].k = k;
        g_mtDie[g_mtDieN].col = (unsigned char)col;
        g_mtDie[g_mtDieN].pow = pow;
        g_mtDie[g_mtDieN].t = MT_DIE_MS;
        g_mtDieN++;
        return;
    }
    {
        int i;
        int worst;
        int wk;
        worst = 0;
        wk = g_mtDie[0].t;
        for (i = 1; i < 48; i++)
            if (g_mtDie[i].t < wk) { wk = g_mtDie[i].t; worst = i; }
        g_mtDie[worst].k = k;
        g_mtDie[worst].col = (unsigned char)col;
        g_mtDie[worst].pow = pow;
        g_mtDie[worst].t = MT_DIE_MS;
    }
}

/* 定下这一轮该在哪儿出道具: 4 连→炸弹, 5 连及以上→闪电, 十字交叉→炸弹.
   道具格从消除标记里拿掉, 留下来当道具 */
static void mt_pick_pow(void)
{
    int r;
    int c;
    int n;
    int col;
    int cnt;
    int pos;
    int i;
    int k;

    g_mtRunN = 0;
    for (r = 0; r < MT_N; r++) {
        c = 0;
        while (c < MT_N && g_mtRunN < 8) {
            col = g_mt[r * MT_N + c];
            cnt = 0;
            while (c + cnt < MT_N && g_mt[r * MT_N + c + cnt] == col) cnt++;
            if (col && cnt >= 4) {
                pos = r * MT_N + c + (cnt - 1) / 2;
                if (g_mtLastA >= 0 && g_mtLastA / MT_N == r &&
                    g_mtLastA % MT_N >= c && g_mtLastA % MT_N < c + cnt) pos = g_mtLastA;
                if (g_mtLastB >= 0 && g_mtLastB / MT_N == r &&
                    g_mtLastB % MT_N >= c && g_mtLastB % MT_N < c + cnt) pos = g_mtLastB;
                g_mtRunPos[g_mtRunN] = pos;
                if (cnt >= 6) g_mtRunPow[g_mtRunN] = 5;      /* 六连: 紫·礼物 */
                else if (cnt >= 5) g_mtRunPow[g_mtRunN] = 2; /* 五连: 白·变色 */
                else g_mtRunPow[g_mtRunN] = 1;               /* 四连: 红·火焰 */
                g_mtRunN++;
            }
            c += (cnt > 0) ? cnt : 1;
        }
    }
    for (c = 0; c < MT_N; c++) {
        r = 0;
        while (r < MT_N && g_mtRunN < 8) {
            col = g_mt[r * MT_N + c];
            cnt = 0;
            while (r + cnt < MT_N && g_mt[(r + cnt) * MT_N + c] == col) cnt++;
            if (col && cnt >= 4) {
                pos = (r + (cnt - 1) / 2) * MT_N + c;
                if (g_mtLastA >= 0 && g_mtLastA % MT_N == c &&
                    g_mtLastA / MT_N >= r && g_mtLastA / MT_N < r + cnt) pos = g_mtLastA;
                if (g_mtLastB >= 0 && g_mtLastB % MT_N == c &&
                    g_mtLastB / MT_N >= r && g_mtLastB / MT_N < r + cnt) pos = g_mtLastB;
                g_mtRunPos[g_mtRunN] = pos;
                if (cnt >= 6) g_mtRunPow[g_mtRunN] = 5;      /* 六连: 紫·礼物 */
                else if (cnt >= 5) g_mtRunPow[g_mtRunN] = 2; /* 五连: 白·变色 */
                else g_mtRunPow[g_mtRunN] = 1;               /* 四连: 红·火焰 */
                g_mtRunN++;
            }
            r += (cnt > 0) ? cnt : 1;
        }
    }
    for (k = 0; k < MT_K && g_mtRunN < 8; k++)
        if (g_mtMarkH[k] && g_mtMarkV[k]) {          /* 十字 / L 形交叉点 */
            int lh;
            int lv;
            lh = g_mtLenH[k];
            lv = g_mtLenV[k];
            g_mtRunPos[g_mtRunN] = k;
            /* 交叉: 长边≥5 给蓝·守卫, 否则绿·丰收 */
            g_mtRunPow[g_mtRunN] = ((lh > lv ? lh : lv) >= 5) ? 4 : 3;
            g_mtRunN++;
        }
    for (n = 0; n < g_mtRunN; n++) {
        k = g_mtRunPos[n];
        if (!g_mt[k]) continue;
        if (mt_pow_rank(g_mtPow[k]) >= mt_pow_rank(g_mtRunPow[n])) continue;
        g_mtPow[k] = g_mtRunPow[n];
        g_mtMark[k] = 0;                             /* 留一颗当图腾, 不消 */
        mt_fx_add(k / MT_N, k % MT_N, 8);            /* 出生星光 */
    }
}

/* 炸弹炸 3×3, 闪电清整行整列; 炸到别的道具就接着炸 —— 这就是互触连锁 */
static void mt_explode(void)
{
    int changed;
    int round;
    int k;
    int r;
    int c;
    int dr;
    int dc;
    int nr;
    int nc;
    int p;

    round = 0;
    changed = 1;
    while (changed && round++ < 12) {
        changed = 0;
        for (k = 0; k < MT_K; k++) {
            if (!g_mtMark[k] || !g_mtPow[k]) continue;
            p = g_mtPow[k];
            g_mtPow[k] = 0;                          /* 只炸一次 */
            r = k / MT_N;
            c = k % MT_N;
            mt_fx_add(r, c, p);
            if (p == 1) {                            /* 红·火焰: 一条轴上两团火球 */
                if (mt_rand() & 1) {
                    for (nc = c - 4; nc <= c + 4; nc++)
                        if (nc >= 0 && nc < MT_N && g_mt[r * MT_N + nc])
                            g_mtMark[r * MT_N + nc] = 1;
                } else {
                    for (nr = r - 4; nr <= r + 4; nr++)
                        if (nr >= 0 && nr < MT_N && g_mt[nr * MT_N + c])
                            g_mtMark[nr * MT_N + c] = 1;
                }
            } else if (p == 2) {                     /* 白·变色: 6 颗改成同色 */
                int col2;
                int n2;
                int gd2;
                col2 = g_mt[k];
                n2 = 0;
                gd2 = 0;
                while (n2 < 6 && gd2++ < 200) {
                    int q2;
                    q2 = mt_rand() % MT_K;
                    if (q2 == k || !g_mt[q2] || g_mtMark[q2]) continue;
                    if (g_mt[q2] == col2) continue;
                    g_mt[q2] = (unsigned char)col2;
                    n2++;
                }
                g_mtMark[k] = 1;
            } else if (p == 3) {                     /* 绿·丰收: 同色全收 */
                int col3;
                col3 = g_mt[k];
                for (nr = 0; nr < MT_K; nr++)
                    if (g_mt[nr] && col3 && g_mt[nr] == col3) g_mtMark[nr] = 1;
            } else if (p == 4) {                     /* 蓝·守卫: 5x5 清场 */
                for (nr = r - 2; nr <= r + 2; nr++) {
                    if (nr < 0 || nr >= MT_N) continue;
                    for (nc = c - 2; nc <= c + 2; nc++) {
                        if (nc < 0 || nc >= MT_N) continue;
                        if (g_mt[nr * MT_N + nc]) g_mtMark[nr * MT_N + nc] = 1;
                    }
                }
            } else if (p == 5) {                     /* 紫·礼物: 再送两枚图腾 */
                int n5;
                int gd5;
                n5 = 0;
                gd5 = 0;
                while (n5 < 2 && gd5++ < 200) {
                    int q5;
                    q5 = mt_rand() % MT_K;
                    if (q5 == k || !g_mt[q5] || g_mtMark[q5] || g_mtPow[q5]) continue;
                    g_mtPow[q5] = 1 + mt_rand() % 4;
                    mt_fx_add(q5 / MT_N, q5 % MT_N, 8);
                    n5++;
                }
                g_mtMark[k] = 1;
            } else if (p == 6) {                     /* 橙·时间: 倒拨 3 步 */
                g_gMoves -= 3;
                if (g_gMoves < 0) g_gMoves = 0;
            } else {                                 /* 黄·财富: 直接加分 */
                g_gScore += 800;
            }
            changed = 1;
        }
    }
}

/* 一直消到没得消为止, 返回连锁层数; 顺手累计本关收集数 */
static int mt_settle(void)
{
    int chain;
    int cnt;
    int k;

    chain = 0;
    while (chain < 20) {
        if (mt_find_marks() <= 0) break;
        chain++;
        mt_pick_pow();                               /* 先定道具位, 它们不消 */
        mt_explode();                                /* 再展开爆炸 */
        cnt = 0;
        for (k = 0; k < MT_K; k++)
            if (g_mtMark[k] && g_mt[k]) cnt++;
        if (!cnt) break;
        g_gScore += 100 * cnt * chain;
        for (k = 0; k < MT_K; k++)
            if (g_mtMark[k] && g_mt[k]) {
                g_mtGot[g_mt[k] - 1]++;
                mt_die_add(k, g_mt[k], g_mtPow[k]);
                g_mt[k] = 0;
                g_mtPow[k] = 0;
            }
        mt_gravity();
    }
    return chain;
}

/* 试一次交换: 返回连锁层数, 0 表示换了没用(已换回去) */
static int mt_try(int a, int b)
{
    int t;
    int chain;
    int k;

    for (k = 0; k < MT_K; k++) g_mtDrop[k] = 0;
    t = g_mt[a];
    g_mt[a] = g_mt[b];
    g_mt[b] = t;
    chain = mt_settle();
    if (!chain) {
        t = g_mt[a];
        g_mt[a] = g_mt[b];
        g_mt[b] = t;
        return 0;
    }
    return chain;
}

static void mt_shuffle(void)
{
    int k;
    int guard;

    guard = 0;
    do {
        for (k = 0; k < MT_K; k++) {
            g_mt[k] = (unsigned char)mt_rand();
            g_mtDrop[k] = 0;
            g_mtPow[k] = 0;
        }
    } while ((mt_find_marks() > 0 || !mt_has_move()) && guard++ < 300);
}

#define S_GAME_HINT_MT_INF "\xE6\x97\xA0\xE9\x99\x90\xE5\x88\xB7\xE5\x88\x86\xEF\xBC\x9A\xE4\xB8\x8D\xE9\x99\x90\xE6\xAD\xA5\xE6\x95\xB0\xEF\xBC\x8C\xE5\x9B\x9B\xE8\xBF\x9E\xE4\xBA\x94\xE8\xBF\x9E\xE7\x85\xA7\xE6\x97\xA7\xE5\x87\xBA\xE9\x81\x93\xE5\x85\xB7"
static void mt_new(int lv)
{
    int k;

    if (lv < 0) lv = 0;
    if (lv > MT_INF) lv = MT_INF;
    g_mtLv = lv;
    if (lv == MT_INF) {
        g_gHint = S_GAME_HINT_MT_INF;
        g_mtTarget = 0;                /* 0 = 无目标色, 只刷分 */
        g_mtNeed = 0;
        g_mtMaxMoves = 0;              /* 0 = 不限步 */
    } else {
        g_gHint = S_GAME_HINT_MATCH;
        g_mtTarget = MT_LV[lv].col;
        g_mtNeed = MT_LV[lv].need;
        g_mtMaxMoves = MT_LV[lv].moves;
    }
    g_mtOver = 0;
    g_gWin = 0;
    g_gScore = 0;
    g_gMoves = 0;
    g_mtBest = 0;
    g_mtSel = -1;
    g_mtAnimT = 0;
    g_mtPopT = 0;
    g_mtPop[0] = 0;
    g_mtLastA = -1;
    g_mtLastB = -1;
    for (k = 0; k < MT_K; k++) g_mtPow[k] = 0;
    for (k = 0; k < MT_COL; k++) g_mtGot[k] = 0;
    g_mtFxn = 0;
    g_mtDieN = 0;
    g_mtSwapA = -1;
    g_mtSwapB = -1;
    g_mtSwapT = 0;
    g_mtBadA = -1;
    g_mtBadB = -1;
    g_mtBadT = 0;
    mt_shuffle();
    {
        int k6;
        int k7;
        k6 = rand() % MT_K;
        g_mtPow[k6] = 6;                     /* 开局一枚时间图腾 */
        k7 = rand() % MT_K;
        if (k7 == k6) k7 = (k7 + 1) % MT_K;
        g_mtPow[k7] = 7;                     /* 再一枚财富图腾 */
    }
}

/* 一次有效交换的收尾: 计分/飘字/判过关/判步数用尽 */
static void mt_do(int a, int b)
{
    int s0;
    int chain;

    if (g_gWin || g_mtOver) return;
    g_mtLastA = a;
    g_mtLastB = b;
    s0 = g_gScore;
    chain = mt_try(a, b);
    if (!chain) return;                     /* 换了没用: 不扣步 */
    g_gMoves++;
    if (chain > g_mtBest) g_mtBest = chain;
    if (chain > 1) sprintf(g_mtPop, "+%d  x%d", g_gScore - s0, chain);
    else sprintf(g_mtPop, "+%d", g_gScore - s0);
    g_mtPopT = MT_POP_MS;
    g_mtAnimT = MT_ANIM_MS;
    g_mtSel = -1;
    if (!mt_has_move()) mt_shuffle();
    if (g_mtTarget > 0 && g_mtGot[g_mtTarget - 1] >= g_mtNeed) {
        g_gWin = 1;
        return;
    }
    if (g_mtMaxMoves > 0 && g_gMoves >= g_mtMaxMoves) g_mtOver = 1;
}

/* 滑到位了, 真算一手; 换了没用就送一个滑回去的动画 */
static void mt_commit(void)
{
    int a;
    int b;
    int s0;

    a = g_mtSwapA;
    b = g_mtSwapB;
    g_mtSwapA = -1;
    g_mtSwapB = -1;
    g_mtSwapT = 0;
    if (a < 0 || b < 0) return;
    s0 = g_gScore;
    mt_do(a, b);
    if (g_gScore == s0 && g_mtAnimT <= 0) {
        g_mtBadA = a;
        g_mtBadB = b;
        g_mtBadT = MT_BAD_MS;
    }
}

/* 先把两格交给动画, 滑到位了再真结算(见 mt_commit) */
static void mt_begin(int a, int b)
{
    if (g_gWin || g_mtOver) return;
    if (g_mtSwapA >= 0) mt_commit();      /* 上一手还没结算, 先结掉 */
    g_mtSwapA = a;
    g_mtSwapB = b;
    g_mtSwapT = MT_SWAP_MS;
    g_mtBadT = 0;
    g_mtSel = -1;
}

static void mt_click(int r, int c)
{
    int k;
    int pr;
    int pc;

    if (g_gWin || g_mtOver) return;
    k = r * MT_N + c;
    if (g_mtSel < 0) { g_mtSel = k; return; }
    if (g_mtSel == k) { g_mtSel = -1; return; }
    pr = g_mtSel / MT_N;
    pc = g_mtSel % MT_N;
    if (abs(pr - r) + abs(pc - c) != 1) {    /* 不相邻: 选中挪过去, 不打断手 */
        g_mtSel = k;
        return;
    }
    {
        int a;
        a = g_mtSel;
        mt_begin(a, k);
    }
}

static void mt_step(HWND hwnd)
{
    if (g_mtAnimT > 0) {
        g_mtAnimT -= GT_MT_MS;
        if (g_mtAnimT < 0) g_mtAnimT = 0;
    }
    if (g_mtPopT > 0) {
        g_mtPopT -= GT_MT_MS;
        if (g_mtPopT < 0) g_mtPopT = 0;
    }
    if (g_mtSwapA >= 0 && g_mtSwapT > 0) {
        g_mtSwapT -= GT_MT_MS;
        if (g_mtSwapT <= 0) mt_commit();
    }
    if (g_mtBadT > 0) {
        g_mtBadT -= GT_MT_MS;
        if (g_mtBadT < 0) g_mtBadT = 0;
    }
    if (g_mtDieN > 0) {
        int i;
        int n;
        n = 0;
        for (i = 0; i < g_mtDieN; i++) {
            g_mtDie[i].t -= GT_MT_MS;
            if (g_mtDie[i].t > 0) {
                if (n != i) g_mtDie[n] = g_mtDie[i];
                n++;
            }
        }
        g_mtDieN = n;
    }
    if (g_mtFxn > 0) {
        int i;
        int n;
        n = 0;
        for (i = 0; i < g_mtFxn; i++) {
            g_mtFx[i].t -= GT_MT_MS;
            if (g_mtFx[i].t > 0) {
                if (n != i) g_mtFx[n] = g_mtFx[i];
                n++;
            }
        }
        g_mtFxn = n;
    }
    InvalidateRect(hwnd, NULL, FALSE);
    if (g_mtAnimT <= 0 && g_mtPopT <= 0 && g_mtFxn <= 0 && g_mtSwapA < 0 &&
        g_mtBadT <= 0 && g_mtDieN <= 0) gtk_stop();
}

/* 一颗几何宝石: 实心圆盘当底, 里面按颜色塞不同形状, 再点一道高光 */
static void mt_gem(HDC hdc, int x, int y, int sz, int col, int sel, int pow)
{
    const Skin *sk = &SKINS[g_skin];
    COLORREF base;
    COLORREF dark;
    COLORREF lite;
    COLORREF ring;
    HBRUSH br;
    HPEN pen;
    HGDIOBJ ob;
    HGDIOBJ op;
    POINT p[8];
    int cx;
    int cy;
    int r;
    int sr;
    int n;

    base = cr_of(MT_C[col - 1]);
    dark = cr_of(mix_rgb(MT_C[col - 1], sk->visor, 62));
    lite = cr_of(mix_rgb(MT_C[col - 1], 0xFFFFFFFFu, 74));
    ring = cr_of(sk->eye);

    cx = x + sz / 2;
    cy = y + sz / 2;
    r = sz * 46 / 100;
    if (r < 4) r = 4;

    br = CreateSolidBrush(base);
    pen = CreatePen(PS_SOLID, 1, dark);
    ob = SelectObject(hdc, br);
    op = SelectObject(hdc, pen);
    Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);

    /* 内部符号: 亮底深边, 一眼能分辨是什么 */
    sr = r * 58 / 100;
    if (sr < 2) sr = 2;
    n = 0;
    if (col == 1) {                             /* 三角 */
        p[0].x = cx;                   p[0].y = cy - sr;
        p[1].x = cx + sr * 87 / 100;   p[1].y = cy + sr * 50 / 100;
        p[2].x = cx - sr * 87 / 100;   p[2].y = cy + sr * 50 / 100;
        n = 3;
    } else if (col == 2) {                      /* 方 */
        p[0].x = cx - sr * 70 / 100;   p[0].y = cy - sr * 70 / 100;
        p[1].x = cx + sr * 70 / 100;   p[1].y = cy - sr * 70 / 100;
        p[2].x = cx + sr * 70 / 100;   p[2].y = cy + sr * 70 / 100;
        p[3].x = cx - sr * 70 / 100;   p[3].y = cy + sr * 70 / 100;
        n = 4;
    } else if (col == 3) {                      /* 菱形 */
        p[0].x = cx;                   p[0].y = cy - sr;
        p[1].x = cx + sr * 70 / 100;   p[1].y = cy;
        p[2].x = cx;                   p[2].y = cy + sr;
        p[3].x = cx - sr * 70 / 100;   p[3].y = cy;
        n = 4;
    } else if (col == 4) {                      /* 五边形 */
        p[0].x = cx;                   p[0].y = cy - sr;
        p[1].x = cx + sr * 95 / 100;   p[1].y = cy - sr * 31 / 100;
        p[2].x = cx + sr * 59 / 100;   p[2].y = cy + sr * 81 / 100;
        p[3].x = cx - sr * 59 / 100;   p[3].y = cy + sr * 81 / 100;
        p[4].x = cx - sr * 95 / 100;   p[4].y = cy - sr * 31 / 100;
        n = 5;
    } else if (col == 5) {                      /* 六边形 */
        p[0].x = cx;                   p[0].y = cy - sr;
        p[1].x = cx + sr * 87 / 100;   p[1].y = cy - sr * 50 / 100;
        p[2].x = cx + sr * 87 / 100;   p[2].y = cy + sr * 50 / 100;
        p[3].x = cx;                   p[3].y = cy + sr;
        p[4].x = cx - sr * 87 / 100;   p[4].y = cy + sr * 50 / 100;
        p[5].x = cx - sr * 87 / 100;   p[5].y = cy - sr * 50 / 100;
        n = 6;
    } else {                                    /* 圆环: 描一圈, 不填 */
        HPEN pn4;
        HGDIOBJ op4;
        HGDIOBJ ob4;
        pn4 = CreatePen(PS_SOLID, 2, lite);
        ob4 = SelectObject(hdc, GetStockObject(NULL_BRUSH));
        op4 = SelectObject(hdc, pn4);
        Ellipse(hdc, cx - sr, cy - sr, cx + sr, cy + sr);
        SelectObject(hdc, ob4);
        SelectObject(hdc, op4);
        DeleteObject(pn4);
        SelectObject(hdc, br);
    }
    if (n > 0) {
        HBRUSH br2;
        HPEN pn2;
        HGDIOBJ ob2;
        HGDIOBJ op2;
        br2 = CreateSolidBrush(lite);
        pn2 = CreatePen(PS_SOLID, 1, dark);     /* 深边: 亮底上勾出轮廓 */
        ob2 = SelectObject(hdc, br2);
        op2 = SelectObject(hdc, pn2);
        Polygon(hdc, p, n);
        SelectObject(hdc, ob2);
        SelectObject(hdc, op2);
        DeleteObject(br2);
        DeleteObject(pn2);
    }

    /* 高光: 左上角一小块浅色 */
    {
        HBRUSH br3;
        HGDIOBJ ob3;
        HGDIOBJ op3;
        int hx;
        int hy;
        int hr;
        br3 = CreateSolidBrush(lite);
        ob3 = SelectObject(hdc, br3);
        op3 = SelectObject(hdc, GetStockObject(NULL_PEN));
        hx = cx - r / 2;
        hy = cy - r * 58 / 100;
        hr = r * 26 / 100;
        if (hr < 2) hr = 2;
        Ellipse(hdc, hx - hr, hy - hr, hx + hr, hy + hr);
        SelectObject(hdc, ob3);
        SelectObject(hdc, op3);
        DeleteObject(br3);
    }
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pen);

    if (pow) {                                  /* 图腾徽标: 图腾色外环 + 深底圆牌 */
        HBRUSH br7;
        HPEN pn7;
        HGDIOBJ ob7;
        HGDIOBJ op7;
        unsigned int rc;
        int mr;
        POINT fp[4];
        int i7;
        int ar7;
        int px7;
        int py7;

        if (pow == 1)      rc = 0xE2574Cu;       /* 红·火焰 */
        else if (pow == 2) rc = 0xE8E8E8u;       /* 白·变色 */
        else if (pow == 3) rc = 0x53BB6Au;       /* 绿·丰收 */
        else if (pow == 4) rc = 0x4790D6u;       /* 蓝·守卫 */
        else if (pow == 5) rc = 0x9F66D2u;       /* 紫·礼物 */
        else if (pow == 6) rc = 0xEF9E38u;       /* 橙·时间 */
        else               rc = 0xEFCB3Cu;       /* 黄·财富 */
        mr = r * 64 / 100;
        if (mr < 3) mr = 3;
        pn7 = CreatePen(PS_SOLID, 2, cr_of(rc));
        ob7 = SelectObject(hdc, GetStockObject(NULL_BRUSH));
        op7 = SelectObject(hdc, pn7);
        Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
        SelectObject(hdc, ob7);
        SelectObject(hdc, op7);
        DeleteObject(pn7);
        br7 = CreateSolidBrush(sk->visor);
        pn7 = CreatePen(PS_SOLID, 1, cr_of(rc));
        ob7 = SelectObject(hdc, br7);
        op7 = SelectObject(hdc, pn7);
        Ellipse(hdc, cx - mr, cy - mr, cx + mr, cy + mr);
        SelectObject(hdc, ob7);
        SelectObject(hdc, op7);
        DeleteObject(br7);
        DeleteObject(pn7);

        if (pow == 1) {                          /* 红·火焰: 白火苗 */
            br7 = CreateSolidBrush(lite);
            ob7 = SelectObject(hdc, br7);
            op7 = SelectObject(hdc, GetStockObject(NULL_PEN));
            fp[0].x = cx;                 fp[0].y = cy - mr;
            fp[1].x = cx + mr * 62 / 100; fp[1].y = cy + mr * 66 / 100;
            fp[2].x = cx - mr * 62 / 100; fp[2].y = cy + mr * 66 / 100;
            Polygon(hdc, fp, 3);
            SelectObject(hdc, ob7);
            SelectObject(hdc, op7);
            DeleteObject(br7);
        } else if (pow == 2) {                   /* 白·变色: 两枚错位方块 */
            br7 = CreateSolidBrush(lite);
            ob7 = SelectObject(hdc, br7);
            op7 = SelectObject(hdc, GetStockObject(NULL_PEN));
            Rectangle(hdc, cx - mr * 62 / 100, cy - mr * 62 / 100,
                      cx + mr * 8 / 100, cy + mr * 8 / 100);
            Rectangle(hdc, cx - mr * 8 / 100, cy - mr * 8 / 100,
                      cx + mr * 62 / 100, cy + mr * 62 / 100);
            SelectObject(hdc, ob7);
            SelectObject(hdc, op7);
            DeleteObject(br7);
        } else if (pow == 3) {                   /* 绿·丰收: 菱形宝石 */
            br7 = CreateSolidBrush(lite);
            ob7 = SelectObject(hdc, br7);
            op7 = SelectObject(hdc, GetStockObject(NULL_PEN));
            fp[0].x = cx;                 fp[0].y = cy - mr;
            fp[1].x = cx + mr * 66 / 100; fp[1].y = cy;
            fp[2].x = cx;                 fp[2].y = cy + mr;
            fp[3].x = cx - mr * 66 / 100; fp[3].y = cy;
            Polygon(hdc, fp, 4);
            SelectObject(hdc, ob7);
            SelectObject(hdc, op7);
            DeleteObject(br7);
        } else if (pow == 4) {                   /* 蓝·守卫: 盾牌 */
            br7 = CreateSolidBrush(lite);
            ob7 = SelectObject(hdc, br7);
            op7 = SelectObject(hdc, GetStockObject(NULL_PEN));
            fp[0].x = cx - mr * 66 / 100; fp[0].y = cy - mr * 72 / 100;
            fp[1].x = cx + mr * 66 / 100; fp[1].y = cy - mr * 72 / 100;
            fp[2].x = cx + mr * 52 / 100; fp[2].y = cy + mr * 20 / 100;
            fp[3].x = cx;                 fp[3].y = cy + mr * 82 / 100;
            fp[4].x = cx - mr * 52 / 100; fp[4].y = cy + mr * 20 / 100;
            Polygon(hdc, fp, 5);
            SelectObject(hdc, ob7);
            SelectObject(hdc, op7);
            DeleteObject(br7);
        } else if (pow == 5) {                   /* 紫·礼物: 礼盒 + 丝带 */
            br7 = CreateSolidBrush(lite);
            ob7 = SelectObject(hdc, br7);
            op7 = SelectObject(hdc, GetStockObject(NULL_PEN));
            Rectangle(hdc, cx - mr * 62 / 100, cy - mr * 22 / 100,
                      cx + mr * 62 / 100, cy + mr * 66 / 100);
            Rectangle(hdc, cx - mr * 78 / 100, cy - mr * 60 / 100,
                      cx + mr * 78 / 100, cy - mr * 22 / 100);
            SelectObject(hdc, ob7);
            SelectObject(hdc, op7);
            DeleteObject(br7);
            pn7 = CreatePen(PS_SOLID, 1, cr_of(mix_rgb(rc, 0x000000u, 40)));
            op7 = SelectObject(hdc, pn7);
            MoveToEx(hdc, cx, cy - mr * 60 / 100, NULL);
            LineTo(hdc, cx, cy + mr * 66 / 100);
            SelectObject(hdc, op7);
            DeleteObject(pn7);
        } else if (pow == 6) {                   /* 橙·时间: 表盘 + 指针 */
            pn7 = CreatePen(PS_SOLID, 1, lite);
            op7 = SelectObject(hdc, pn7);
            ob7 = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Ellipse(hdc, cx - mr * 70 / 100, cy - mr * 70 / 100,
                    cx + mr * 70 / 100, cy + mr * 70 / 100);
            MoveToEx(hdc, cx, cy, NULL);
            LineTo(hdc, cx, cy - mr * 56 / 100);
            MoveToEx(hdc, cx, cy, NULL);
            LineTo(hdc, cx + mr * 44 / 100, cy + mr * 12 / 100);
            SelectObject(hdc, ob7);
            SelectObject(hdc, op7);
            DeleteObject(pn7);
        } else {                                 /* 黄·财富: 硬币(实心圆挖心) */
            br7 = CreateSolidBrush(lite);
            ob7 = SelectObject(hdc, br7);
            op7 = SelectObject(hdc, GetStockObject(NULL_PEN));
            Ellipse(hdc, cx - mr * 72 / 100, cy - mr * 72 / 100,
                    cx + mr * 72 / 100, cy + mr * 72 / 100);
            SelectObject(hdc, ob7);
            SelectObject(hdc, op7);
            DeleteObject(br7);
            pn7 = CreatePen(PS_SOLID, 2, cr_of(mix_rgb(rc, 0x000000u, 30)));
            op7 = SelectObject(hdc, pn7);
            ob7 = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Ellipse(hdc, cx - mr * 40 / 100, cy - mr * 40 / 100,
                    cx + mr * 40 / 100, cy + mr * 40 / 100);
            SelectObject(hdc, ob7);
            SelectObject(hdc, op7);
            DeleteObject(pn7);
        }
    }

    if (sel) {                                  /* 选中: 外面套一圈亮环 */
        HPEN pn2;
        HGDIOBJ op2;
        HGDIOBJ ob2;
        pn2 = CreatePen(PS_SOLID, 2, ring);
        ob2 = SelectObject(hdc, GetStockObject(NULL_BRUSH));
        op2 = SelectObject(hdc, pn2);
        Ellipse(hdc, cx - r - 3, cy - r - 3, cx + r + 3, cy + r + 3);
        SelectObject(hdc, ob2);
        SelectObject(hdc, op2);
        DeleteObject(pn2);
    }
}

/* 爆炸/闪电/出生 的即时特效: 全是算出来的环和光带, 不走图片 */
static void mt_fx_paint(HDC hdc)
{
    int i;
    int ph;
    int cx;
    int cy;
    int rr;
    int w;
    int t;
    int n9;
    unsigned int rc;
    HBRUSH br;
    HPEN pn;
    HGDIOBJ ob;
    HGDIOBJ op;

    for (i = 0; i < g_mtFxn; i++) {
        ph = (MT_FX_MS - g_mtFx[i].t) * 100 / MT_FX_MS;
        if (ph < 0) ph = 0;
        if (ph > 100) ph = 100;
        cx = g_bx + g_mtFx[i].c * g_cell + g_cell / 2;
        cy = g_by + g_mtFx[i].r * g_cell + g_cell / 2;
        t = g_mtFx[i].type;

        if (t == 1 || t == 4) {                  /* 红火焰 / 蓝守卫: 十字光带 */
            if (t == 1) rc = 0xE2574Cu;
            else        rc = 0x4790D6u;
            w = g_cell * (100 - ph) / 200;
            if (w < 1) w = 1;
            br = CreateSolidBrush(cr_of(mix_rgb(rc, g_c_panel, ph)));
            ob = SelectObject(hdc, br);
            op = SelectObject(hdc, GetStockObject(NULL_PEN));
            Rectangle(hdc, cx - w, cy - g_cell * 3 / 2, cx + w, cy + g_cell * 3 / 2);
            Rectangle(hdc, cx - g_cell * 3 / 2, cy - w, cx + g_cell * 3 / 2, cy + w);
            SelectObject(hdc, ob);
            SelectObject(hdc, op);
            DeleteObject(br);
            if (ph < 50) {                       /* 中心亮核 */
                w = g_cell / 2 * (50 - ph) / 50;
                if (w < 2) w = 2;
                br = CreateSolidBrush(cr_of(mix_rgb(mix_rgb(rc, 0xFFFFFFu, 72), g_c_panel, ph * 2)));
                ob = SelectObject(hdc, br);
                SelectObject(hdc, GetStockObject(NULL_PEN));
                Ellipse(hdc, cx - w, cy - w, cx + w, cy + w);
                SelectObject(hdc, ob);
                DeleteObject(br);
            }
        } else {                                 /* 其余: 扩散环 (+彩点/亮核) */
            if (t == 2)      rc = 0xFFFFFFu;     /* 白·变色 */
            else if (t == 3) rc = 0x53BB6Au;     /* 绿·丰收 */
            else if (t == 5) rc = 0x9F66D2u;     /* 紫·礼物 */
            else if (t == 6) rc = 0xEF9E38u;     /* 橙·时间 */
            else if (t == 7) rc = 0xEFCB3Cu;     /* 黄·财富 */
            else             rc = 0xFFFFFFu;     /* 出生星光 */
            rr = g_cell / 2 + g_cell * ((t == 8) ? 1 : 3) * ph / 100;
            pn = CreatePen(PS_SOLID, (ph < 50) ? 2 : 1, cr_of(mix_rgb(rc, g_c_panel, ph)));
            ob = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            op = SelectObject(hdc, pn);
            Ellipse(hdc, cx - rr, cy - rr, cx + rr, cy + rr);
            SelectObject(hdc, ob);
            SelectObject(hdc, op);
            DeleteObject(pn);
            if (t == 7 && ph < 40) {             /* 财富: 金核闪一下 */
                w = g_cell / 2 * (40 - ph) / 40;
                if (w < 2) w = 2;
                br = CreateSolidBrush(cr_of(mix_rgb(0xFFF3C0u, g_c_panel, ph * 2)));
                ob = SelectObject(hdc, br);
                SelectObject(hdc, GetStockObject(NULL_PEN));
                Ellipse(hdc, cx - w, cy - w, cx + w, cy + w);
                SelectObject(hdc, ob);
                DeleteObject(br);
            }
            if (t == 3 || t == 5) {              /* 丰收/礼物: 六粒点飞出去 */
                int ar9;
                ar9 = g_cell / 10;
                if (ar9 < 2) ar9 = 2;
                for (n9 = 0; n9 < 6; n9++) {
                    int px9;
                    int py9;
                    int ax9;
                    int ay9;
                    if (n9 == 0)      { px9 = 100;  py9 = 0; }
                    else if (n9 == 1) { px9 = 50;   py9 = 87; }
                    else if (n9 == 2) { px9 = -50;  py9 = 87; }
                    else if (n9 == 3) { px9 = -100; py9 = 0; }
                    else if (n9 == 4) { px9 = -50;  py9 = -87; }
                    else              { px9 = 50;   py9 = -87; }
                    ax9 = cx + rr * px9 / 100;
                    ay9 = cy + rr * py9 / 100;
                    br = CreateSolidBrush(cr_of(mix_rgb(MT_C[n9], g_c_panel, ph)));
                    ob = SelectObject(hdc, br);
                    op = SelectObject(hdc, GetStockObject(NULL_PEN));
                    Ellipse(hdc, ax9 - ar9, ay9 - ar9, ax9 + ar9, ay9 + ar9);
                    SelectObject(hdc, ob);
                    SelectObject(hdc, op);
                    DeleteObject(br);
                }
            }
            if (t == 2 && ph < 60) {             /* 变色: 白色小十字闪 */
                br = CreateSolidBrush(cr_of(mix_rgb(0xFFFFFFu, g_c_panel, ph)));
                ob = SelectObject(hdc, br);
                SelectObject(hdc, GetStockObject(NULL_PEN));
                w = g_cell / 2;
                Rectangle(hdc, cx - w, cy - 1, cx + w + 1, cy + 2);
                Rectangle(hdc, cx - 1, cy - w, cx + 2, cy + w + 1);
                SelectObject(hdc, ob);
                DeleteObject(br);
            }
        }
    }
}

static void mt_paint(HDC hdc)
{
    int i;
    int j;
    int k;
    int x;
    int y;
    int sz;
    int dy;
    int dc;
    int saved;
    int fy;

    g_rr(hdc, g_bx - GS(6), g_by - GS(6), g_bc * g_cell + GS(12), g_br * g_cell + GS(12),
         GS(14), g_c_panel, g_c_line);

    saved = SaveDC(hdc);
    IntersectClipRect(hdc, g_bx, g_by, g_bx + g_bc * g_cell, g_by + g_br * g_cell);
    sz = g_cell - GS(4);
    for (i = 0; i < MT_N; i++)
        for (j = 0; j < MT_N; j++) {
            k = i * MT_N + j;
            if (!g_mt[k]) continue;
            dy = 0;
            dc = g_mtDrop[k];
            if (g_mtAnimT > 0 && dc) dy = dc * g_cell * g_mtAnimT / MT_ANIM_MS;
            x = g_bx + j * g_cell;
            y = g_by + i * g_cell - dy;
            if (g_mtSwapT > 0 && k == g_mtSwapA) {
                int sw;
                sw = MT_SWAP_MS - g_mtSwapT;
                x += (g_mtSwapB % MT_N - j) * g_cell * sw / MT_SWAP_MS;
                y += (g_mtSwapB / MT_N - i) * g_cell * sw / MT_SWAP_MS;
            } else if (g_mtSwapT > 0 && k == g_mtSwapB) {
                int sw;
                sw = MT_SWAP_MS - g_mtSwapT;
                x += (g_mtSwapA % MT_N - j) * g_cell * sw / MT_SWAP_MS;
                y += (g_mtSwapA / MT_N - i) * g_cell * sw / MT_SWAP_MS;
            } else if (g_mtBadT > 0 && k == g_mtBadA) {
                x += (g_mtBadB % MT_N - j) * g_cell * g_mtBadT / MT_BAD_MS;
                y += (g_mtBadB / MT_N - i) * g_cell * g_mtBadT / MT_BAD_MS;
            } else if (g_mtBadT > 0 && k == g_mtBadB) {
                x += (g_mtBadA % MT_N - j) * g_cell * g_mtBadT / MT_BAD_MS;
                y += (g_mtBadA / MT_N - i) * g_cell * g_mtBadT / MT_BAD_MS;
            }
            if (g_mtPow[k] && dy > 0) {           /* 道具下落留一道同色拖尾 */
                HBRUSH brT;
                HGDIOBJ obT;
                unsigned int tc;
                int tw;
                if (g_mtPow[k] == 1) tc = 0xFFB03Cu;
                else if (g_mtPow[k] == 2) tc = 0x9CD8FFu;
                else if (g_mtPow[k] == 3) tc = 0xFF8A3Cu;
                else if (g_mtPow[k] == 4) tc = 0xFFE06Au;
                else tc = 0x7CE0A8u;
                tw = sz / 3;
                brT = CreateSolidBrush(cr_of(mix_rgb(tc, g_c_panel, 55)));
                obT = SelectObject(hdc, brT);
                SelectObject(hdc, GetStockObject(NULL_PEN));
                Rectangle(hdc, x + sz / 2 - tw / 2, y + sz, x + sz / 2 + tw / 2, y + sz + dy + 2);
                SelectObject(hdc, obT);
                DeleteObject(brT);
            }
            mt_gem(hdc, x + GS(2), y + GS(2), sz, g_mt[k], k == g_mtSel, g_mtPow[k]);
        }
    /* 碎块: 原地缩小 + 四道碎片飞出去 */
    if (g_mtDieN > 0) {
        int i2;
        for (i2 = 0; i2 < g_mtDieN; i2++) {
            int dk;
            int dph;
            int dcx;
            int dcy;
            int dsz;
            int dlen;
            HPEN pn;
            HGDIOBJ op;
            dk = g_mtDie[i2].k;
            dph = (MT_DIE_MS - g_mtDie[i2].t) * 100 / MT_DIE_MS;
            if (dph < 0) dph = 0;
            if (dph > 100) dph = 100;
            dcx = g_bx + (dk % MT_N) * g_cell + g_cell / 2;
            dcy = g_by + (dk / MT_N) * g_cell + g_cell / 2;
            dsz = sz * (100 - dph * 100 / 55) / 100;
            if (dsz > 2) mt_gem(hdc, dcx - dsz / 2, dcy - dsz / 2, dsz,
                                g_mtDie[i2].col, 0, 0);
            dlen = g_cell / 2 * dph / 100 + 2;
            pn = CreatePen(PS_SOLID, 2,
                           cr_of(mix_rgb(0xFFFFFFu, g_c_panel, dph)));
            op = SelectObject(hdc, pn);
            MoveToEx(hdc, dcx - dlen, dcy - dlen, NULL);
            LineTo(hdc, dcx - dlen - g_cell / 6, dcy - dlen - g_cell / 6);
            MoveToEx(hdc, dcx + dlen, dcy - dlen, NULL);
            LineTo(hdc, dcx + dlen + g_cell / 6, dcy - dlen - g_cell / 6);
            MoveToEx(hdc, dcx - dlen, dcy + dlen, NULL);
            LineTo(hdc, dcx - dlen - g_cell / 6, dcy + dlen + g_cell / 6);
            MoveToEx(hdc, dcx + dlen, dcy + dlen, NULL);
            LineTo(hdc, dcx + dlen + g_cell / 6, dcy + dlen + g_cell / 6);
            SelectObject(hdc, op);
            DeleteObject(pn);
        }
    }
    if (g_mtFxn > 0) mt_fx_paint(hdc);
    RestoreDC(hdc, saved);

    if (g_mtPopT > 0) {
        fy = (MT_POP_MS - g_mtPopT) * GS(22) / MT_POP_MS;
        g_txt(hdc, g_mtPop, g_bx, g_by + g_br * g_cell / 2 - GS(14) - fy,
              g_bc * g_cell, GS(34), g_gFontBig, g_c_text,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}



/* ---- 2048 ---- */
static void g2048_put(void)
{
    int i;
    int n;
    int k;

    n = 0;
    for (i = 0; i < 16; i++) if (!g_b2[i]) n++;
    if (!n) return;
    k = rand() % n;
    for (i = 0; i < 16; i++) {
        if (!g_b2[i]) {
            if (k == 0) {
                g_b2[i] = (unsigned char)((rand() % 10) < 9 ? 1 : 2);
                return;
            }
            k--;
        }
    }
}

static void g2048_new(void)
{
    int i;
    g_undoOk = 0;
    for (i = 0; i < 16; i++) g_b2[i] = 0;
    g_gScore = 0;
    g_gMoves = 0;
    g_gWin = 0;
    g2048_put();
    g2048_put();
}

static unsigned char *g2048_slot(unsigned char *t, int dir, int i, int j)
{
    if (dir == 0) return &t[i * 4 + j];
    if (dir == 3) return &t[i * 4 + (3 - j)];
    if (dir == 1) return &t[j * 4 + i];
    return &t[(3 - j) * 4 + i];
}

static int g2048_slide(int dir)      /* 0 左 1 上 2 下 3 右; 返回是否有变化 */
{
    unsigned char t[16];
    int i;
    int j;
    int k;
    int n;
    int cnt;
    int changed;
    unsigned char line[4];

    for (i = 0; i < 16; i++) t[i] = g_b2[i];
    changed = 0;
    for (i = 0; i < 4; i++) {
        cnt = 0;
        for (j = 0; j < 4; j++) line[j] = 0;
        for (j = 0; j < 4; j++) {
            unsigned char v;
            v = *g2048_slot(t, dir, i, j);
            if (v) line[cnt++] = v;
        }
        for (k = 0; k + 1 < cnt; k++) {
            if (line[k] == line[k + 1]) {
                line[k]++;
                g_gScore += 1 << line[k];
                if (line[k] >= 11) g_gWin = 1;
                n = k + 1;
                while (n + 1 < cnt) { line[n] = line[n + 1]; n++; }
                line[cnt - 1] = 0;
                cnt--;
            }
        }
        for (j = 0; j < 4; j++) {
            unsigned char *p;
            p = g2048_slot(g_b2, dir, i, j);
            if (*p != line[j]) changed = 1;
            *p = line[j];
        }
    }
    return changed;
}

static int g2048_can_move(void)
{
    int i;
    int j;
    int v;

    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++) {
            v = g_b2[i * 4 + j];
            if (!v) return 1;
            if (j + 1 < 4 && g_b2[i * 4 + j + 1] == v) return 1;
            if (i + 1 < 4 && g_b2[(i + 1) * 4 + j] == v) return 1;
        }
    return 0;
}

static void g2048_undo(void)
{
    int i;

    if (!g_undoOk) return;
    for (i = 0; i < 16; i++) g_b2[i] = g_b2Undo[i];
    g_gScore = g_undoScore;
    g_gMoves = g_undoMoves;
    g_gWin = g_undoWin;
    g_undoOk = 0;                       /* 一步只撤一次, 不给连撤成空盘 */
}

static void g2048_move(int dir)
{
    int i;

    for (i = 0; i < 16; i++) g_b2Undo[i] = g_b2[i];
    g_undoScore = g_gScore;
    g_undoMoves = g_gMoves;
    g_undoWin = g_gWin;
    if (!g2048_slide(dir)) return;
    g_gMoves++;
    g2048_put();
    g_undoOk = 1;
}

static COLORREF g2048_tile(int exp, COLORREF *fg)
{
    const Skin *s = &SKINS[g_skin];
    int k;
    unsigned c;

    if (exp <= 0) {
        *fg = g_c_sub;
        return g_c_cell;
    }
    k = exp * 16;
    if (k > 84) k = 84;
    c = mix_rgb(s->body, s->eye, k);
    if (exp >= 7) c = mix_rgb(c, s->visor, 26);
    *fg = (exp >= 3) ? cr_of(mix_rgb(s->visor, 0xFFFFFFFFu, 96)) : g_c_text;
    return cr_of(c);
}

static void g2048_paint(HDC hdc)
{
    int i;
    int j;
    int x;
    int y;
    int exp;
    char buf[16];
    COLORREF fg;
    COLORREF fill;

    g_rr(hdc, g_bx - GS(6), g_by - GS(6), g_bc * g_cell + GS(12), g_br * g_cell + GS(12),
         GS(14), g_c_panel, g_c_line);
    for (i = 0; i < g_br; i++)
        for (j = 0; j < g_bc; j++) {
            exp = g_b2[i * 4 + j];
            x = g_bx + j * g_cell;
            y = g_by + i * g_cell;
            fill = g2048_tile(exp, &fg);
            g_rr(hdc, x + GS(3), y + GS(3), g_cell - GS(6), g_cell - GS(6), GS(9), fill, fill);
            if (exp) {
                sprintf(buf, "%d", 1 << exp);
                g_txt(hdc, buf, x, y, g_cell, g_cell, (exp >= 5 ? g_gFontBig : g_gFont), fg,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
        }
}

/* ==================== 俄罗斯方块 ==================== */
#define TET_W 10
#define TET_H 18
#define TET_PN 7
#define GT_TET 5

static const unsigned int TET_C[TET_PN] = {
    0xFF4FC3F7u, 0xFF7986CBu, 0xFFFFB74Du, 0xFFFFD54Fu,
    0xFF81C784u, 0xFFBA68C8u, 0xFFE57373u
};

/* 每种块 4 个旋转, 每旋转 4 个格 (行,列), 都在 4x4 盒内 */
static const signed char TET_SH[TET_PN][4][4][2] = {
    {   /* I */
        { {1,0},{1,1},{1,2},{1,3} },
        { {0,2},{1,2},{2,2},{3,2} },
        { {2,0},{2,1},{2,2},{2,3} },
        { {0,1},{1,1},{2,1},{3,1} }
    },
    {   /* J */
        { {0,0},{1,0},{1,1},{1,2} },
        { {0,1},{0,2},{1,1},{2,1} },
        { {0,0},{0,1},{0,2},{1,2} },
        { {0,1},{1,1},{2,0},{2,1} }
    },
    {   /* L */
        { {0,2},{1,0},{1,1},{1,2} },
        { {0,1},{1,1},{2,1},{2,2} },
        { {0,0},{0,1},{0,2},{1,0} },
        { {0,0},{0,1},{1,1},{2,1} }
    },
    {   /* O */
        { {0,1},{0,2},{1,1},{1,2} },
        { {0,1},{0,2},{1,1},{1,2} },
        { {0,1},{0,2},{1,1},{1,2} },
        { {0,1},{0,2},{1,1},{1,2} }
    },
    {   /* S */
        { {0,1},{0,2},{1,0},{1,1} },
        { {0,1},{1,1},{1,2},{2,2} },
        { {1,1},{1,2},{2,0},{2,1} },
        { {0,0},{1,0},{1,1},{2,1} }
    },
    {   /* T */
        { {0,1},{1,0},{1,1},{1,2} },
        { {0,1},{1,1},{1,2},{2,1} },
        { {1,0},{1,1},{1,2},{2,1} },
        { {0,1},{1,0},{1,1},{2,1} }
    },
    {   /* Z */
        { {0,0},{0,1},{1,1},{1,2} },
        { {0,2},{1,1},{1,2},{2,1} },
        { {1,0},{1,1},{2,1},{2,2} },
        { {0,1},{1,0},{1,1},{2,0} }
    }
};

static unsigned char g_tetB[TET_H][TET_W];
static int g_tetType;
static int g_tetRot;
static int g_tetX;
static int g_tetY;
static int g_tetNext;
static int g_tetLines;
static int g_tetLv;
static int g_tetOver;
static int g_tetMs;

static int tet_fit(int t, int rot, int px, int py)
{
    int i;
    int r;
    int c;

    for (i = 0; i < 4; i++) {
        r = py + TET_SH[t][rot][i][0];
        c = px + TET_SH[t][rot][i][1];
        if (c < 0 || c >= TET_W || r >= TET_H) return 0;
        if (r >= 0 && g_tetB[r][c]) return 0;
    }
    return 1;
}

static void tet_spawn(void)
{
    g_tetType = g_tetNext;
    g_tetNext = rand() % TET_PN;
    g_tetRot = 0;
    g_tetX = 3;
    g_tetY = 0;
    if (!tet_fit(g_tetType, 0, g_tetX, g_tetY)) g_tetOver = 1;
}

static void tet_new(void)
{
    int i;
    int j;

    for (i = 0; i < TET_H; i++)
        for (j = 0; j < TET_W; j++) g_tetB[i][j] = 0;
    g_gScore = 0;
    g_gMoves = 0;
    g_gWin = 0;
    g_tetLines = 0;
    g_tetLv = 1;
    g_tetOver = 0;
    g_tetNext = rand() % TET_PN;
    tet_spawn();
    g_tetOver = 0;
}

static int tet_lock(void)
{
    int i;
    int r;
    int c;
    int j;
    int n;
    int full;

    for (i = 0; i < 4; i++) {
        r = g_tetY + TET_SH[g_tetType][g_tetRot][i][0];
        c = g_tetX + TET_SH[g_tetType][g_tetRot][i][1];
        if (r >= 0 && r < TET_H && c >= 0 && c < TET_W)
            g_tetB[r][c] = (unsigned char)(g_tetType + 1);
    }
    n = 0;
    for (r = TET_H - 1; r >= 0; r--) {
        full = 1;
        for (c = 0; c < TET_W; c++) if (!g_tetB[r][c]) { full = 0; break; }
        if (!full) continue;
        for (j = r; j > 0; j--)
            for (c = 0; c < TET_W; c++) g_tetB[j][c] = g_tetB[j - 1][c];
        for (c = 0; c < TET_W; c++) g_tetB[0][c] = 0;
        n++;
        r++;                       /* 上移的那行占到本行, 再检一遍 */
    }
    return n;
}

static void tet_land(void)
{
    static const int SC[5] = { 0, 100, 300, 500, 800 };
    int n;

    n = tet_lock();
    if (n) {
        g_gScore += SC[n] * g_tetLv;
        g_tetLines += n;
        g_tetLv = g_tetLines / 10 + 1;
        if (g_tetLv > 12) g_tetLv = 12;
    }
    tet_spawn();
}

static void tet_down(void)
{
    if (g_tetOver) return;
    if (tet_fit(g_tetType, g_tetRot, g_tetX, g_tetY + 1)) g_tetY++;
    else tet_land();
}

static void tet_move(int dx)
{
    if (g_tetOver) return;
    if (tet_fit(g_tetType, g_tetRot, g_tetX + dx, g_tetY)) {
        g_tetX += dx;
        g_gMoves++;
    }
}

static void tet_rot(void)
{
    int nr;
    int k;
    static const int KICK[5] = { 0, -1, 1, -2, 2 };

    if (g_tetOver) return;
    nr = (g_tetRot + 1) & 3;
    for (k = 0; k < 5; k++)
        if (tet_fit(g_tetType, nr, g_tetX + KICK[k], g_tetY)) {
            g_tetRot = nr;
            g_tetX += KICK[k];
            g_gMoves++;
            return;
        }
}

static void tet_hard(void)
{
    int guard;

    if (g_tetOver) return;
    guard = 0;
    while (tet_fit(g_tetType, g_tetRot, g_tetX, g_tetY + 1) && guard < TET_H) {
        g_tetY++;
        g_gScore += 2;
        guard++;
    }
    tet_land();
}

/* 一个格: 圆角实心块 */
static void tet_block(HDC hdc, int x, int y, int cell, int type)
{
    COLORREF c;

    c = cr_of(TET_C[type]);
    g_rr(hdc, x + GS(2), y + GS(2), cell - GS(4), cell - GS(4), GS(5), c, c);
    /* 左上一道浅色高光, 让块有体积 */
    g_rr(hdc, x + GS(4), y + GS(4), cell - GS(8), GS(3), GS(2),
         cr_of(mix_rgb(0xFFFFFFFFu, TET_C[type], 42)), cr_of(mix_rgb(0xFFFFFFFFu, TET_C[type], 42)));
}

static void tet_paint(HDC hdc)
{
    int i;
    int j;
    int x;
    int y;
    int gy;
    int k;
    int r;
    int c;
    int px0;
    int py0;
    int cell2;
    COLORREF cc;

    g_rr(hdc, g_bx - GS(8), g_by - GS(8), TET_W * g_cell + GS(16), TET_H * g_cell + GS(16),
         GS(12), g_c_panel, g_c_line);
    g_fill(hdc, cr_of(0xFFF7F9FCu), g_bx, g_by, TET_W * g_cell, TET_H * g_cell);
    {
        HPEN gp;
        HGDIOBJ gpo;
        gp = CreatePen(PS_SOLID, 1, cr_of(0xFFE7ECF3u));
        gpo = SelectObject(hdc, gp);
        for (i = 0; i <= TET_H; i++) {
            MoveToEx(hdc, g_bx, g_by + i * g_cell, NULL);
            LineTo(hdc, g_bx + TET_W * g_cell, g_by + i * g_cell);
        }
        for (j = 0; j <= TET_W; j++) {
            MoveToEx(hdc, g_bx + j * g_cell, g_by, NULL);
            LineTo(hdc, g_bx + j * g_cell, g_by + TET_H * g_cell);
        }
        SelectObject(hdc, gpo);
        DeleteObject(gp);
    }
    for (i = 0; i < TET_H; i++)
        for (j = 0; j < TET_W; j++)
            if (g_tetB[i][j]) tet_block(hdc, g_bx + j * g_cell, g_by + i * g_cell, g_cell, g_tetB[i][j] - 1);
    if (g_tetOver) return;

    /* 落点预览 */
    gy = g_tetY;
    while (gy < TET_H && tet_fit(g_tetType, g_tetRot, g_tetX, gy + 1)) gy++;
    cc = cr_of(mix_rgb(0xFFF4F7FBu, TET_C[g_tetType], 30));
    for (k = 0; k < 4; k++) {
        r = gy + TET_SH[g_tetType][g_tetRot][k][0];
        c = g_tetX + TET_SH[g_tetType][g_tetRot][k][1];
        if (r < 0 || r >= TET_H || c < 0 || c >= TET_W) continue;
        g_rr(hdc, g_bx + c * g_cell + GS(2), g_by + r * g_cell + GS(2),
             g_cell - GS(4), g_cell - GS(4), GS(5), cc, cr_of(TET_C[g_tetType]));
    }
    if (!g_tetOver)
        for (k = 0; k < 4; k++) {
            r = g_tetY + TET_SH[g_tetType][g_tetRot][k][0];
            c = g_tetX + TET_SH[g_tetType][g_tetRot][k][1];
            if (r < 0 || r >= TET_H || c < 0 || c >= TET_W) continue;
            tet_block(hdc, g_bx + c * g_cell, g_by + r * g_cell, g_cell, g_tetType);
        }

    /* 右边: 下一个 + 分数 */
    px0 = g_bx + TET_W * g_cell + GS(12);
    py0 = g_by + GS(26);
    cell2 = GS(12);
    g_txt(hdc, S_GAME_NXTPIECE, px0, py0 - GS(19), GS(62), GS(17), g_gFont, g_c_sub,
          DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    g_rr(hdc, px0 - GS(3), py0 - GS(3), cell2 * 4 + GS(6), cell2 * 4 + GS(6), GS(6),
         g_c_panel, g_c_line);
    for (k = 0; k < 4; k++) {
        r = TET_SH[g_tetNext][0][k][0];
        c = TET_SH[g_tetNext][0][k][1];
        g_rr(hdc, px0 + c * cell2 + GS(1), py0 + r * cell2 + GS(1),
             cell2 - GS(2), cell2 - GS(2), GS(3),
             cr_of(TET_C[g_tetNext]), cr_of(TET_C[g_tetNext]));
    }
    g_txt(hdc, S_GAME_SCORE, px0, py0 + cell2 * 4 + GS(24), GS(60), GS(18), g_gFont,
          g_c_sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    {
        char tb[16];
        sprintf(tb, "%d", g_gScore);
        g_txt(hdc, tb, px0, py0 + cell2 * 4 + GS(42), GS(60), GS(20), g_gFont, g_c_text,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    if (g_tetOver)
        g_txt(hdc, S_GAME_OVER, g_bx, g_by + TET_H * g_cell / 2 - GS(14), TET_W * g_cell, GS(28),
              g_gFontBig, g_c_text, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

/* ==================== 连连看 ==================== */
#define LK_R 8
#define LK_C 10
#define LK_W (LK_C + 2)
#define LK_H (LK_R + 2)
#define LK_LV_COUNT 6
#define LK_PN 8
#define GT_LINK 6

static const unsigned int LK_C8[LK_PN] = {
    0xFFEF5350u, 0xFFFFA726u, 0xFFFFD54Fu, 0xFF66BB6Au,
    0xFF26C6DAu, 0xFF5C9BE8u, 0xFFAB47BCu, 0xFF8D6E63u
};

static unsigned char g_lk[LK_H][LK_W];
static int g_lkLv;
static int g_lkSel;
static int g_lkLeft;
static int g_lkFxT;
static int g_lkFxR1;
static int g_lkFxC1;
static int g_lkFxR2;
static int g_lkFxC2;
static int g_lkFxT1;                  /* 刚消掉的两块图案, 给销毁动画用 */
static int g_lkFxT2;
static int g_lkPt[8];                 /* 连线路径: 行,列 交替 */
static int g_lkNp;

static int lk_free(int r, int c)
{
    if (r < 0 || r >= LK_H || c < 0 || c >= LK_W) return 0;
    return g_lk[r][c] == 0;
}

/* 同行/同列, 中间全空 */
static int lk_line(int r1, int c1, int r2, int c2)
{
    int i;
    int lo;
    int hi;

    if (r1 == r2) {
        lo = c1 < c2 ? c1 : c2;
        hi = c1 < c2 ? c2 : c1;
        for (i = lo + 1; i < hi; i++) if (g_lk[r1][i]) return 0;
        return 1;
    }
    if (c1 == c2) {
        lo = r1 < r2 ? r1 : r2;
        hi = r1 < r2 ? r2 : r1;
        for (i = lo + 1; i < hi; i++) if (g_lk[i][c1]) return 0;
        return 1;
    }
    return 0;
}

/* 一个拐点 */
static int lk_corner(int r1, int c1, int r2, int c2)
{
    if (lk_free(r1, c2) && lk_line(r1, c1, r1, c2) && lk_line(r1, c2, r2, c2)) return 1;
    if (lk_free(r2, c1) && lk_line(r1, c1, r2, c1) && lk_line(r2, c1, r2, c2)) return 1;
    return 0;
}

/* 零/一/二拐点全部试一遍 */
static int lk_ok(int r1, int c1, int r2, int c2)
{
    int r;
    int c;

    if (r1 == r2 && c1 == c2) return 0;
    if (lk_line(r1, c1, r2, c2)) return 1;
    if (lk_corner(r1, c1, r2, c2)) return 1;
    for (c = c1 - 1; c >= 0; c--) {
        if (!lk_free(r1, c)) break;
        if (lk_corner(r1, c, r2, c2)) return 1;
    }
    for (c = c1 + 1; c < LK_W; c++) {
        if (!lk_free(r1, c)) break;
        if (lk_corner(r1, c, r2, c2)) return 1;
    }
    for (r = r1 - 1; r >= 0; r--) {
        if (!lk_free(r, c1)) break;
        if (lk_corner(r, c1, r2, c2)) return 1;
    }
    for (r = r1 + 1; r < LK_H; r++) {
        if (!lk_free(r, c1)) break;
        if (lk_corner(r, c1, r2, c2)) return 1;
    }
    return 0;
}

/* ---- 把判定过的连通关系落成一条折线: 记拐点 ---- */
static void lk_pt(int r, int c)
{
    if (g_lkNp < 8) {
        g_lkPt[g_lkNp * 2] = r;
        g_lkPt[g_lkNp * 2 + 1] = c;
        g_lkNp++;
    }
}

/* 两拐: 先横到第 cm 列, 竖直走, 再横到终点 */
static int lk_path_v(int r1, int c1, int cm, int r2, int c2)
{
    if (!lk_free(r1, cm) || !lk_free(r2, cm)) return 0;
    if (!lk_line(r1, c1, r1, cm)) return 0;
    if (!lk_line(r1, cm, r2, cm)) return 0;
    if (!lk_line(r2, cm, r2, c2)) return 0;
    g_lkNp = 0;
    lk_pt(r1, c1); lk_pt(r1, cm); lk_pt(r2, cm); lk_pt(r2, c2);
    return 1;
}

/* 两拐: 先竖到第 rm 行, 横着走, 再竖到终点 */
static int lk_path_h(int r1, int c1, int rm, int r2, int c2)
{
    if (!lk_free(rm, c1) || !lk_free(rm, c2)) return 0;
    if (!lk_line(r1, c1, rm, c1)) return 0;
    if (!lk_line(rm, c1, rm, c2)) return 0;
    if (!lk_line(rm, c2, r2, c2)) return 0;
    g_lkNp = 0;
    lk_pt(r1, c1); lk_pt(rm, c1); lk_pt(rm, c2); lk_pt(r2, c2);
    return 1;
}

/* 和 lk_ok 同口径地找一条路, 点写进 g_lkPt (含首尾) */
static int lk_path(int r1, int c1, int r2, int c2)
{
    int r;
    int c;

    g_lkNp = 0;
    if (r1 == r2 && c1 == c2) return 0;
    if (lk_line(r1, c1, r2, c2)) {
        lk_pt(r1, c1); lk_pt(r2, c2);
        return 1;
    }
    if (lk_free(r1, c2) && lk_line(r1, c1, r1, c2) && lk_line(r1, c2, r2, c2)) {
        lk_pt(r1, c1); lk_pt(r1, c2); lk_pt(r2, c2);
        return 1;
    }
    if (lk_free(r2, c1) && lk_line(r1, c1, r2, c1) && lk_line(r2, c1, r2, c2)) {
        lk_pt(r1, c1); lk_pt(r2, c1); lk_pt(r2, c2);
        return 1;
    }
    for (c = c1 - 1; c >= 0; c--) {
        if (!lk_free(r1, c)) break;
        if (lk_path_v(r1, c1, c, r2, c2)) return 1;
    }
    for (c = c1 + 1; c < LK_W; c++) {
        if (!lk_free(r1, c)) break;
        if (lk_path_v(r1, c1, c, r2, c2)) return 1;
    }
    for (r = r1 - 1; r >= 0; r--) {
        if (!lk_free(r, c1)) break;
        if (lk_path_h(r1, c1, r, r2, c2)) return 1;
    }
    for (r = r1 + 1; r < LK_H; r++) {
        if (!lk_free(r, c1)) break;
        if (lk_path_h(r1, c1, r, r2, c2)) return 1;
    }
    return 0;
}

/* 盘面格 -> 像素. 外圈那一行/列(0 和 LK_*+-1) 贴在板子外侧半个格 */
static int lk_gx(int c)
{
    int off;

    if (c <= 0) {
        off = g_cell / 2;
        if (off > g_bx - GS(2)) off = g_bx - GS(2);
        if (off < GS(4)) off = GS(4);
        return g_bx - off;
    }
    if (c >= LK_W - 1) {
        off = g_cell / 2;
        if (off > GS(16)) off = GS(16);
        return g_bx + LK_C * g_cell + off;
    }
    return g_bx + (c - 1) * g_cell + g_cell / 2;
}

static int lk_gy(int r)
{
    int off;

    if (r <= 0) {
        off = g_cell / 2;
        if (off < GS(4)) off = GS(4);
        return g_by - off;
    }
    if (r >= LK_H - 1) return g_by + LK_R * g_cell + g_cell / 2;
    return g_by + (r - 1) * g_cell + g_cell / 2;
}

/* 盘上还有没有可消的一对 */
static int lk_any(void)
{
    int r1;
    int c1;
    int r2;
    int c2;
    int t;

    for (r1 = 0; r1 < LK_H; r1++)
        for (c1 = 0; c1 < LK_W; c1++) {
            t = g_lk[r1][c1];
            if (!t) continue;
            for (r2 = r1; r2 < LK_H; r2++)
                for (c2 = 0; c2 < LK_W; c2++) {
                    if (r2 == r1 && c2 <= c1) continue;
                    if (g_lk[r2][c2] != t) continue;
                    if (lk_ok(r1, c1, r2, c2)) return 1;
                }
        }
    return 0;
}

static void lk_shuffle(void)
{
    unsigned char pos[LK_R * LK_C];
    int i;
    int j;
    int k;
    int n;
    int t;
    int guard;

    n = 0;
    for (i = 1; i <= LK_R; i++)
        for (j = 1; j <= LK_C; j++)
            if (g_lk[i][j]) pos[n++] = g_lk[i][j];
    if (n < 4) return;
    for (guard = 0; guard < 60; guard++) {
        for (i = n - 1; i > 0; i--) {
            k = rand() % (i + 1);
            t = pos[i]; pos[i] = pos[k]; pos[k] = (unsigned char)t;
        }
        k = 0;
        for (i = 1; i <= LK_R; i++)
            for (j = 1; j <= LK_C; j++)
                if (g_lk[i][j]) g_lk[i][j] = pos[k++];
        if (lk_any()) return;
    }
}

static void lk_new(int lv)
{
    unsigned char tmp[LK_R * LK_C];
    int i;
    int j;
    int k;
    int n;
    int ty;
    int nt;

    for (i = 0; i < LK_H; i++)
        for (j = 0; j < LK_W; j++) g_lk[i][j] = 0;
    g_lkLv = lv;
    g_lkSel = -1;
    g_lkFxT = 0;
    g_lkFxT1 = 0;
    g_lkFxT2 = 0;
    g_lkNp = 0;
    g_gScore = 0;
    g_gMoves = 0;
    g_gWin = 0;
    nt = 6 + lv;
    if (nt > LK_PN) nt = LK_PN;
    n = LK_R * LK_C;
    for (i = 0; i < n / 2; i++) {
        ty = rand() % nt + 1;
        tmp[i * 2] = (unsigned char)ty;
        tmp[i * 2 + 1] = (unsigned char)ty;
    }
    for (i = n - 1; i > 0; i--) {
        k = rand() % (i + 1);
        ty = tmp[i]; tmp[i] = tmp[k]; tmp[k] = (unsigned char)ty;
    }
    for (i = 0; i < LK_R; i++)
        for (j = 0; j < LK_C; j++)
            g_lk[i + 1][j + 1] = tmp[i * LK_C + j];
    g_lkLeft = n / 2;
    if (!lk_any()) lk_shuffle();
}

static void lk_click(int r0, int c0)
{
    int r;
    int c;
    int sr;
    int sc;
    int t;

    r = r0 + 1;
    c = c0 + 1;
    if (!g_lk[r][c]) { g_lkSel = -1; return; }
    if (g_lkSel < 0) { g_lkSel = r * LK_W + c; return; }
    if (g_lkSel == r * LK_W + c) { g_lkSel = -1; return; }
    sr = g_lkSel / LK_W;
    sc = g_lkSel % LK_W;
    t = g_lk[sr][sc];
    if (t == g_lk[r][c] && lk_ok(sr, sc, r, c)) {
        lk_path(sr, sc, r, c);         /* 线要在清格子之前算, 否则路径判定就空了 */
        g_lk[sr][sc] = 0;
        g_lk[r][c] = 0;
        g_lkLeft--;
        g_gScore += 10 + g_lkLv * 2;
        g_gMoves++;
        g_lkFxR1 = sr; g_lkFxC1 = sc;
        g_lkFxR2 = r;  g_lkFxC2 = c;
        g_lkFxT1 = t;
        g_lkFxT2 = t;
        g_lkFxT = 8;                   /* 8 拍 × 65ms = 520ms */
        g_lkSel = -1;
        if (g_lkLeft <= 0) { g_gWin = 1; return; }
        if (!lk_any()) lk_shuffle();
    } else {
        g_lkSel = r * LK_W + c;
    }
}

static void lk_shape(HDC hdc, int cx, int cy, int r, int type, COLORREF c)
{
    HBRUSH br;
    HBRUSH bh;
    HGDIOBJ ob;
    HGDIOBJ op;
    POINT p[6];

    br = CreateSolidBrush(c);
    ob = SelectObject(hdc, br);
    op = SelectObject(hdc, GetStockObject(NULL_PEN));
    if (type == 1) {
        Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
    } else if (type == 2) {
        SelectObject(hdc, ob);
        SelectObject(hdc, op);
        DeleteObject(br);
        g_rr(hdc, cx - r, cy - r, 2 * r, 2 * r, GS(5), c, c);
        return;
    } else if (type == 3) {
        p[0].x = cx;     p[0].y = cy - r;
        p[1].x = cx + r; p[1].y = cy + r;
        p[2].x = cx - r; p[2].y = cy + r;
        Polygon(hdc, p, 3);
    } else if (type == 4) {
        p[0].x = cx;     p[0].y = cy - r;
        p[1].x = cx + r; p[1].y = cy;
        p[2].x = cx;     p[2].y = cy + r;
        p[3].x = cx - r; p[3].y = cy;
        Polygon(hdc, p, 4);
    } else if (type == 5) {
        p[0].x = cx + r;         p[0].y = cy;
        p[1].x = cx + r / 2;     p[1].y = cy + r * 87 / 100;
        p[2].x = cx - r / 2;     p[2].y = cy + r * 87 / 100;
        p[3].x = cx - r;         p[3].y = cy;
        p[4].x = cx - r / 2;     p[4].y = cy - r * 87 / 100;
        p[5].x = cx + r / 2;     p[5].y = cy - r * 87 / 100;
        Polygon(hdc, p, 6);
    } else if (type == 6) {
        SelectObject(hdc, ob);
        SelectObject(hdc, op);
        DeleteObject(br);
        g_rr(hdc, cx - r, cy - r / 3, 2 * r, 2 * r / 3 + 1, GS(2), c, c);
        g_rr(hdc, cx - r / 3, cy - r, 2 * r / 3 + 1, 2 * r, GS(2), c, c);
        return;
    } else if (type == 7) {
        p[0].x = cx - r; p[0].y = cy - r;
        p[1].x = cx + r; p[1].y = cy - r;
        p[2].x = cx;     p[2].y = cy + r;
        Polygon(hdc, p, 3);
    } else {
        Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
        bh = CreateSolidBrush(g_c_panel);
        SelectObject(hdc, bh);
        Ellipse(hdc, cx - r * 5 / 9, cy - r * 5 / 9, cx + r * 5 / 9, cy + r * 5 / 9);
        SelectObject(hdc, br);
        DeleteObject(bh);
    }
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
}

static void lk_paint(HDC hdc)
{
    int i;
    int j;
    int x;
    int y;
    int t;
    COLORREF chl;

    chl = cr_of(0xFFFFE082u);
    g_rr(hdc, g_bx - GS(6), g_by - GS(6), LK_C * g_cell + GS(12), LK_R * g_cell + GS(12),
         GS(12), g_c_panel, g_c_line);
    for (i = 0; i < LK_R; i++)
        for (j = 0; j < LK_C; j++) {
            t = g_lk[i + 1][j + 1];
            x = g_bx + j * g_cell;
            y = g_by + i * g_cell;
            if (!t) {
                g_fill(hdc, g_c_panel, x + 2, y + 2, g_cell - 4, g_cell - 4);
                continue;
            }
            if (g_lkSel == (i + 1) * LK_W + (j + 1))
                g_rr(hdc, x + GS(1), y + GS(1), g_cell - GS(2), g_cell - GS(2), GS(8),
                     chl, cr_of(0xFFFFA000u));
            else
                g_rr(hdc, x + GS(2), y + GS(2), g_cell - GS(4), g_cell - GS(4), GS(8),
                     cr_of(0xFFF9FBFDu), cr_of(0xFFE4EAF1u));
            lk_shape(hdc, x + g_cell / 2, y + g_cell / 2, g_cell / 2 - GS(4), t,
                     cr_of(LK_C8[t - 1]));
        }
    if (g_lkFxT > 0) {
        int ph;
        int s2;
        int k;
        int cx2;
        int cy2;
        int ty;
        int rad;
        HGDIOBJ ob2;
        HPEN pn2;
        POINT pts[8];
        static const int LKDS[8] = { 100, 105, 98, 88, 74, 58, 38, 18 };

        ph = 8 - g_lkFxT;              /* 0 = 刚连上, 7 = 快没 */
        if (ph < 0) ph = 0;
        if (ph > 7) ph = 7;

        /* 连线: 沿真实拐点走, 外面一圈浅黄再叠一根橙的芯 */
        if (ph <= 3 && g_lkNp >= 2) {
            k = g_lkNp;
            if (k > 8) k = 8;
            for (i = 0; i < k; i++) {
                pts[i].x = lk_gx(g_lkPt[i * 2 + 1]);
                pts[i].y = lk_gy(g_lkPt[i * 2]);
            }
            pn2 = CreatePen(PS_SOLID, GS(ph == 0 ? 7 : 5), cr_of(0xFFFFE0B2u));
            ob2 = SelectObject(hdc, pn2);
            Polyline(hdc, pts, k);
            SelectObject(hdc, ob2);
            DeleteObject(pn2);
            pn2 = CreatePen(PS_SOLID, GS(ph == 0 ? 3 : 2), cr_of(0xFFF4511Eu));
            ob2 = SelectObject(hdc, pn2);
            Polyline(hdc, pts, k);
            SelectObject(hdc, ob2);
            DeleteObject(pn2);
        }

        /* 两块: 先被顶大一下, 再缩到没有; 前 3 拍带一圈扩散光环 */
        s2 = g_cell * LKDS[ph] / 100;
        for (k = 0; k < 2; k++) {
            if (k == 0) {
                cx2 = lk_gx(g_lkFxC1);
                cy2 = lk_gy(g_lkFxR1);
                ty = g_lkFxT1;
            } else {
                cx2 = lk_gx(g_lkFxC2);
                cy2 = lk_gy(g_lkFxR2);
                ty = g_lkFxT2;
            }
            if (ph <= 3) {
                rad = g_cell / 2 + GS(2) + GS(4) * ph;
                pn2 = CreatePen(PS_SOLID, GS(2), cr_of(mix_rgb(0xFFFFB300u, 0xFFFDFAF3u, 30 + ph * 28)));
                ob2 = SelectObject(hdc, pn2);
                SelectObject(hdc, GetStockObject(NULL_BRUSH));
                Ellipse(hdc, cx2 - rad, cy2 - rad, cx2 + rad, cy2 + rad);
                SelectObject(hdc, ob2);
                DeleteObject(pn2);
            }
            if (s2 < GS(6)) continue;
            g_rr(hdc, cx2 - s2 / 2, cy2 - s2 / 2, s2, s2, GS(8) * s2 / g_cell,
                 cr_of(0xFFF9FBFDu), cr_of(0xFFE4EAF1u));
            i = 0;
            i = s2 * (g_cell / 2 - GS(4)) / g_cell;
            if (ty > 0 && i > 0) lk_shape(hdc, cx2, cy2, i, ty, cr_of(LK_C8[ty - 1]));
        }
    }
}

/* ---- 角色: 当前配色的浮空机小号版, 表情跟随胜负 ---- */
static void game_mascot(HDC hdc, int x, int y, int w, int h)
{
    const Skin *s = &SKINS[g_skin];
    HBRUSH br;
    HPEN pen;
    HGDIOBJ ob;
    HGDIOBJ op;
    int sw;
    int sh;
    int sx;
    int sy;
    int px;
    int py;
    int pw;
    int ph;
    int ex;
    int ey;
    int er;
    COLORREF cbody;
    COLORREF cedge;
    COLORREF cvis;
    COLORREF ceye;
    COLORREF cant;
    COLORREF ccore;

    cbody = cr_of(s->body);
    cedge = cr_of(s->outline);
    cvis = cr_of(s->visor);
    ceye = cr_of(s->eye);
    cant = cr_of(s->ant);
    ccore = cr_of(s->core);

    /* 光圈: GDI 没有 alpha, 用一层很浅的实心椭圆 + 一圈亮边 */
    br = CreateSolidBrush(cr_of(mix_rgb(s->body, s->core, 34)));
    pen = CreatePen(PS_SOLID, 1, ccore);
    ob = SelectObject(hdc, br);
    op = SelectObject(hdc, pen);
    Ellipse(hdc, x + w / 8, y + h - h / 6, x + w - w / 8, y + h);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pen);

    sw = w - h / 6;
    sh = h / 2;
    sx = x + (w - sw) / 2;
    sy = y + h / 8;

    /* 天线 */
    pen = CreatePen(PS_SOLID, 1, cant);
    op = SelectObject(hdc, pen);
    MoveToEx(hdc, sx + sw / 2, sy, NULL);
    LineTo(hdc, sx + sw / 2, sy);
    SelectObject(hdc, op);
    DeleteObject(pen);

    /* 壳 */
    g_rr(hdc, sx, sy, sw, sh, h / 5, cbody, cedge);

    /* 屏 */
    pw = sw - sw / 5;
    ph = sh * 6 / 10;
    px = sx + (sw - pw) / 2;
    py = sy + (sh - ph) / 2;
    g_rr(hdc, px, py, pw, ph, ph / 3, cvis, cvis);

    /* 眼: 平常圆眼, 通关眯成两条杠 */
    er = ph / 4;
    if (er < 2) er = 2;
    ex = px + pw / 3;
    ey = py + ph / 2;
    br = CreateSolidBrush(ceye);
    ob = SelectObject(hdc, br);
    if (g_gWin) {
        RoundRect(hdc, ex - er, ey - 1, ex + er, ey + 2, 3, 3);
        RoundRect(hdc, px + pw - pw / 3 - er, ey - 1, px + pw - pw / 3 + er, ey + 2, 3, 3);
    } else {
        Ellipse(hdc, ex - er, ey - er, ex + er, ey + er);
        Ellipse(hdc, px + pw - pw / 3 - er, ey - er, px + pw - pw / 3 + er, ey + er);
    }
    SelectObject(hdc, ob);
    DeleteObject(br);

    /* 天线球 (画在壳之后: 壳体不盖掉它) */
    br = CreateSolidBrush(cant);
    ob = SelectObject(hdc, br);
    Ellipse(hdc, sx + sw / 2 - h / 14, sy - h / 14, sx + sw / 2 + h / 14, sy + h / 14);
    SelectObject(hdc, ob);
    DeleteObject(br);
}


static int g_board_cell(int x, int y, int *r, int *c)
{
    int cc;
    int rr;

    if (x < g_bx || y < g_by) return 0;
    cc = (x - g_bx) / g_cell;
    rr = (y - g_by) / g_cell;
    if (rr < 0 || rr >= g_br || cc < 0 || cc >= g_bc) return 0;
    *r = rr;
    *c = cc;
    return 1;
}

/* ---- 数字华容道: 从完成态倒着走 300 步打乱, 天然可解 ---- */
static void puz_new(void)
{
    int i;
    int n;
    int empty;
    int cand[4];
    int cc;

    for (i = 0; i < 16; i++) g_tile[i] = (unsigned char)(i + 1);
    g_tile[15] = 0;
    empty = 15;
    for (n = 0; n < 320; n++) {
        int r;
        int c;
        int k;
        cc = 0;
        r = empty / 4;
        c = empty % 4;
        if (r > 0) cand[cc++] = empty - 4;
        if (r < 3) cand[cc++] = empty + 4;
        if (c > 0) cand[cc++] = empty - 1;
        if (c < 3) cand[cc++] = empty + 1;
        k = cand[rand() % cc];
        g_tile[empty] = g_tile[k];
        g_tile[k] = 0;
        empty = k;
    }
    g_gMoves = 0;
    g_gWin = 0;
}

static int puz_solved(void)
{
    int i;
    for (i = 0; i < 15; i++) if (g_tile[i] != i + 1) return 0;
    return g_tile[15] == 0;
}

static void puz_click(int r, int c)
{
    int i;
    int er;
    int ec;
    int k;

    er = -1;
    for (i = 0; i < 16; i++) if (!g_tile[i]) { er = i / 4; ec = i % 4; }
    if (er < 0) return;
    if (abs(r - er) + abs(c - ec) != 1) return;
    k = r * 4 + c;
    g_tile[er * 4 + ec] = g_tile[k];
    g_tile[k] = 0;
    g_gMoves++;
    if (puz_solved()) g_gWin = 1;
}

static void puz_paint(HDC hdc)
{
    const Skin *s = &SKINS[g_skin];
    int i;
    int j;
    int v;
    int x;
    int y;
    char buf[8];
    COLORREF fill;
    COLORREF fg;

    g_rr(hdc, g_bx - GS(6), g_by - GS(6), g_bc * g_cell + GS(12), g_br * g_cell + GS(12),
         GS(14), g_c_panel, g_c_line);
    fill = cr_of(mix_rgb(s->body, s->eye, 62));
    fg = cr_of(s->visor);
    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++) {
            v = g_tile[i * 4 + j];
            x = g_bx + j * g_cell;
            y = g_by + i * g_cell;
            if (!v) {
                g_rr(hdc, x + GS(3), y + GS(3), g_cell - GS(6), g_cell - GS(6), GS(9),
                     g_c_cell, g_c_cell);
                continue;
            }
            g_rr(hdc, x + GS(3), y + GS(3), g_cell - GS(6), g_cell - GS(6), GS(9), fill, fill);
            sprintf(buf, "%d", v);
            g_txt(hdc, buf, x, y, g_cell, g_cell, g_gFontBig, fg,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
}

/* ---- 推箱子 ---- */
/* 8 关, 箱子与墙逐关变多; 每关都由反向拉箱生成(把箱子从目标拉出来),
   所以正着推回去一定可行 —— 可解性是构造出来的, 不是碰运气 */
static const char *SOKO_L0[7] = {
    "#######",
    "#     #",
    "#    @#",
    "#   . #",
    "#   $ #",
    "#     #",
    "#######"
};
static const char *SOKO_L1[8] = {
    "########",
    "#  .   #",
    "#  $ @ #",
    "#    $ #",
    "#      #",
    "#   .  #",
    "#      #",
    "########"
};
static const char *SOKO_L2[9] = {
    "#########",
    "#  . .  #",
    "# ##  $@#",
    "#       #",
    "#    ## #",
    "#    $  #",
    "#   . $ #",
    "#       #",
    "#########"
};
static const char *SOKO_L3[9] = {
    "#########",
    "#  . .  #",
    "#  ###$ #",
    "#   $ @ #",
    "#     $ #",
    "#  ###  #",
    "#  .    #",
    "#       #",
    "#########"
};
static const char *SOKO_L4[9] = {
    "#########",
    "#  . .  #",
    "# ##  $ #",
    "#       #",
    "#    ## #",
    "#       #",
    "# $ . $@#",
    "#       #",
    "#########"
};
static const char *SOKO_L5[9] = {
    "#########",
    "#   .   #",
    "#  ###  #",
    "#   $@  #",
    "# $     #",
    "# $###  #",
    "#   ..  #",
    "#       #",
    "#########"
};
static const char *SOKO_L6[9] = {
    "##########",
    "#   . .  #",
    "#  ####  #",
    "#      $ #",
    "#  $@$   #",
    "#  ####  #",
    "# $ . .  #",
    "#        #",
    "##########"
};
static const char *SOKO_L7[9] = {
    "##########",
    "#  . .   #",
    "#  ####  #",
    "#   @$   #",
    "#    $   #",
    "#  ####  #",
    "#  . .$$ #",
    "#        #",
    "##########"
};

typedef struct {
    const char **rows;
    int r;
    int c;
} SokoLv;

static const SokoLv SOKO_LV[SOKO_LV_COUNT] = {
    { SOKO_L0, 7, 7 },
    { SOKO_L1, 8, 8 },
    { SOKO_L2, 9, 9 },
    { SOKO_L3, 9, 9 },
    { SOKO_L4, 9, 9 },
    { SOKO_L5, 9, 9 },
    { SOKO_L6, 9, 10 },
    { SOKO_L7, 9, 10 }
};

static void soko_new(int lv)
{
    const char **rows;
    int i;
    int j;
    int r;
    int c;
    char ch;

    if (lv < 0 || lv >= SOKO_LV_COUNT) lv = 0;
    rows = SOKO_LV[lv].rows;
    r = SOKO_LV[lv].r;
    c = SOKO_LV[lv].c;
    g_br = r;
    g_bc = c;
    g_px = 1;
    g_py = 1;
    for (i = 0; i < SOKO_MAX; i++) { g_map[i] = 0; g_box[i] = 0; }
    for (i = 0; i < r; i++)
        for (j = 0; j < c; j++) {
            ch = rows[i][j];
            if (ch == '#') g_map[i * c + j] = 1;
            else if (ch == '.' || ch == '*' || ch == '+') g_map[i * c + j] = 2;
            if (ch == '$' || ch == '*') g_box[i * c + j] = 1;
            if (ch == '@' || ch == '+') { g_px = j; g_py = i; }
        }
    g_gMoves = 0;
    g_gWin = 0;
    g_sokoLv = lv;
}

static int soko_solved(void)
{
    int i;
    for (i = 0; i < g_br * g_bc; i++) if (g_box[i] && g_map[i] != 2) return 0;
    return 1;
}

static void soko_move(int dr, int dc)
{
    int nr;
    int nc;
    int ni;
    int br2;
    int bc2;
    int bi;

    nr = g_py + dr;
    nc = g_px + dc;
    if (nr < 0 || nr >= g_br || nc < 0 || nc >= g_bc) return;
    ni = nr * g_bc + nc;
    if (g_map[ni] == 1) return;
    if (g_box[ni]) {
        br2 = nr + dr;
        bc2 = nc + dc;
        if (br2 < 0 || br2 >= g_br || bc2 < 0 || bc2 >= g_bc) return;
        bi = br2 * g_bc + bc2;
        if (g_map[bi] == 1 || g_box[bi]) return;
        g_box[ni] = 0;
        g_box[bi] = 1;
    }
    g_py = nr;
    g_px = nc;
    g_gMoves++;
    if (soko_solved()) g_gWin = 1;
}

static void soko_paint(HDC hdc)
{
    const Skin *s = &SKINS[g_skin];
    int i;
    int j;
    int x;
    int y;
    int k;
    COLORREF wall;
    COLORREF floorc;
    COLORREF boxc;
    COLORREF boxt;
    COLORREF dotc;
    COLORREF bodyc;
    COLORREF eyec;
    COLORREF visorc;

    wall = cr_of(mix_rgb(s->visor, s->body, 52));
    floorc = g_c_cell;
    boxc = cr_of(mix_rgb(s->body, s->eye, 46));
    boxt = cr_of(mix_rgb(s->body, s->eye, 78));
    dotc = cr_of(mix_rgb(s->visor, s->body, 58));
    bodyc = cr_of(s->body);
    eyec = cr_of(s->eye);
    visorc = cr_of(s->visor);

    for (i = 0; i < g_br; i++)
        for (j = 0; j < g_bc; j++) {
            k = i * g_bc + j;
            x = g_bx + j * g_cell;
            y = g_by + i * g_cell;
            if (g_map[k] == 1) {
                g_rr(hdc, x + GS(1), y + GS(1), g_cell - GS(2), g_cell - GS(2), GS(4), wall, wall);
                continue;
            }
            g_rr(hdc, x + GS(1), y + GS(1), g_cell - GS(2), g_cell - GS(2), GS(4),
                 floorc, floorc);
            if (g_map[k] == 2 && !g_box[k]) {
                int r2;
                r2 = g_cell / 5;
                {
                    HBRUSH br3;
                    HGDIOBJ ob3;
                    br3 = CreateSolidBrush(dotc);
                    ob3 = SelectObject(hdc, br3);
                    Ellipse(hdc, x + g_cell / 2 - r2, y + g_cell / 2 - r2,
                            x + g_cell / 2 + r2, y + g_cell / 2 + r2);
                    SelectObject(hdc, ob3);
                    DeleteObject(br3);
                }
            }
            if (g_box[k]) {
                /* 箱子: 实心块 + 一道浅内框, 不然一堆同色方块看不出"箱子" */
                g_rr(hdc, x + GS(4), y + GS(4), g_cell - GS(8), g_cell - GS(8), GS(6),
                     (g_map[k] == 2 ? boxt : boxc), (g_map[k] == 2 ? boxt : boxc));
                g_rr(hdc, x + GS(8), y + GS(8), g_cell - GS(16), g_cell - GS(16), GS(4),
                     (g_map[k] == 2 ? boxt : boxc), bodyc);
            }
            if (i == g_py && j == g_px) {
                int pw;
                int px2;
                int py2;
                HBRUSH br4;
                HGDIOBJ ob4;
                pw = g_cell * 6 / 10;
                px2 = x + (g_cell - pw) / 2;
                py2 = y + (g_cell - pw) / 2;
                g_rr(hdc, px2, py2, pw, pw, pw / 4, bodyc, visorc);
                br4 = CreateSolidBrush(eyec);
                ob4 = SelectObject(hdc, br4);
                {
                    int er;
                    er = pw / 5;
                    if (er < 1) er = 1;
                    Ellipse(hdc, px2 + pw / 4 - er, py2 + pw / 2 - er,
                            px2 + pw / 4 + er, py2 + pw / 2 + er);
                    Ellipse(hdc, px2 + pw - pw / 4 - er, py2 + pw / 2 - er,
                            px2 + pw - pw / 4 + er, py2 + pw / 2 + er);
                }
                SelectObject(hdc, ob4);
                DeleteObject(br4);
            }
        }
}

/* ---- 接水管: DFS 生成树 -> 必然可解; 水从左上角流到右下角的出口 ---- */
/* 16 个方向(每 22.5° 一档)的单位向量, 百分制; 0 = 正上, 顺时针 */
static const int g_dirX[16] = { 0, 38, 71, 92, 100, 92, 71, 38, 0, -38, -71, -92, -100, -92, -71, -38 };
static const int g_dirY[16] = { -100, -92, -71, -38, 0, 38, 71, 92, 100, 92, 71, 38, 0, -38, -71, -92 };

/* 正在转的那格, 0..4 = 0°/22.5°/45°/67.5°/90° 的中间姿态 */
static int pipe_anim_phase(void)
{
    int t;
    int p;

    if (g_pipeAnimIdx < 0) return 0;
    t = (int)(GetTickCount() - g_pipeAnimT0);
    if (t < 0) t = 0;
    p = (t * 5) / GT_PIPE_MS;
    if (p > 4) p = 4;
    return p;
}


static unsigned char pipe_open(int i)
{
    int r;
    int b;

    r = g_pipeRot[i] & 3;
    b = g_pipeBase[i];
    while (r-- > 0) b = ((b << 1) | (b >> 3)) & 0x0F;
    return (unsigned char)b;
}

/* 从 0 号格灌水, 沿开口一路扩散; 返回通到水的格数, 顺便写 g_pipeWet 供绘制 */
static int pipe_flow(void)
{
    int q[PIPE_MAX];
    int qh;
    int qt;
    int i;
    int cur;
    int rr;
    int cc;
    int n;
    unsigned char o;
    unsigned char on;

    n = g_br * g_bc;
    for (i = 0; i < PIPE_MAX; i++) g_pipeWet[i] = 0;
    qh = 0;
    qt = 0;
    q[qt++] = 0;
    g_pipeWet[0] = 1;
    while (qh < qt) {
        cur = q[qh++];
        rr = cur / g_bc;
        cc = cur % g_bc;
        o = pipe_open(cur);
        if ((o & 1) && rr > 0) {
            i = cur - g_bc;
            on = pipe_open(i);
            if (!g_pipeWet[i] && (on & 4)) { g_pipeWet[i] = 1; q[qt++] = i; }
        }
        if ((o & 4) && rr < g_br - 1) {
            i = cur + g_bc;
            on = pipe_open(i);
            if (!g_pipeWet[i] && (on & 1)) { g_pipeWet[i] = 1; q[qt++] = i; }
        }
        if ((o & 8) && cc > 0) {
            i = cur - 1;
            on = pipe_open(i);
            if (!g_pipeWet[i] && (on & 2)) { g_pipeWet[i] = 1; q[qt++] = i; }
        }
        if ((o & 2) && cc < g_bc - 1) {
            i = cur + 1;
            on = pipe_open(i);
            if (!g_pipeWet[i] && (on & 8)) { g_pipeWet[i] = 1; q[qt++] = i; }
        }
    }
    return qt;
}

/* 第 lv 关: 盘面 6+l v 见方, 关卡越高管子越歪、额外支路越多 */
static void pipe_new(int lv)
{
    int vis[PIPE_MAX];
    int stack[PIPE_MAX];
    int sp;
    int i;
    int k;
    int cur;
    int rr;
    int cc;
    int nc;
    int nb[4];
    int n;
    int extra;
    int a;
    int b;
    int tryi;

    static const int PIPE_SZ[PIPE_COUNT] = { 6, 7, 8, 9, 10, 10 };
    if (lv < 0 || lv >= PIPE_COUNT) lv = 0;
    g_pipeLv = lv;
    g_br = PIPE_SZ[lv];
    g_bc = PIPE_SZ[lv];
    n = g_br * g_bc;
    extra = 6 + lv * 3;                 /* 6 / 9 / 12 / 15 / 18 / 21 条多余支路 */
    for (i = 0; i < PIPE_MAX; i++) {
        g_pipeBase[i] = 0;
        g_pipeRot[i] = 0;
        g_pipeWet[i] = 0;
        vis[i] = 0;
    }

    sp = 0;
    stack[0] = 0;
    vis[0] = 1;
    while (sp >= 0) {
        cur = stack[sp];
        rr = cur / g_bc;
        cc = cur % g_bc;
        nc = 0;
        if (rr > 0 && !vis[cur - g_bc]) nb[nc++] = cur - g_bc;
        if (rr < g_br - 1 && !vis[cur + g_bc]) nb[nc++] = cur + g_bc;
        if (cc > 0 && !vis[cur - 1]) nb[nc++] = cur - 1;
        if (cc < g_bc - 1 && !vis[cur + 1]) nb[nc++] = cur + 1;
        if (!nc) {
            sp--;
            continue;
        }
        k = nb[rand() % nc];
        if (k == cur - g_bc) {
            g_pipeBase[cur] |= 1;
            g_pipeBase[k] |= 4;
        } else if (k == cur + g_bc) {
            g_pipeBase[cur] |= 4;
            g_pipeBase[k] |= 1;
        } else if (k == cur - 1) {
            g_pipeBase[cur] |= 8;
            g_pipeBase[k] |= 2;
        } else {
            g_pipeBase[cur] |= 2;
            g_pipeBase[k] |= 8;
        }
        vis[k] = 1;
        stack[++sp] = k;
    }

    /* 多连几条边, 让盘面出现三通四通; 生成树保证仍然可解 */
    for (i = 0; i < extra; i++) {
        a = rand() % n;
        rr = a / g_bc;
        cc = a % g_bc;
        nc = 0;
        if (rr > 0) nb[nc++] = a - g_bc;
        if (rr < g_br - 1) nb[nc++] = a + g_bc;
        if (cc > 0) nb[nc++] = a - 1;
        if (cc < g_bc - 1) nb[nc++] = a + 1;
        b = nb[rand() % nc];
        if (b == a - g_bc) { g_pipeBase[a] |= 1; g_pipeBase[b] |= 4; }
        else if (b == a + g_bc) { g_pipeBase[a] |= 4; g_pipeBase[b] |= 1; }
        else if (b == a - 1) { g_pipeBase[a] |= 8; g_pipeBase[b] |= 2; }
        else { g_pipeBase[a] |= 2; g_pipeBase[b] |= 8; }
    }

    /* 随机转乱, 既不能开局就通, 也不能一格都不通(那样看着像水没流) */
    for (tryi = 0; tryi < 24; tryi++) {
        for (i = 1; i < n; i++) g_pipeRot[i] = (unsigned char)(rand() & 3);
        k = pipe_flow();
        if (k >= 2 && !g_pipeWet[n - 1]) break;      /* 出口不能一开局就通 */
    }
    g_pipeRot[0] = 0;                  /* 水源格不转, 它永远朝盘内 */
    if (pipe_flow() >= n) {
        g_pipeRot[1] = (unsigned char)(rand() & 3);
        pipe_flow();
    }
    g_gMoves = 0;
    g_gWin = 0;
}

/* 转完一格: 真正改朝向, 判胜负 */
static void pipe_anim_step(HWND hwnd)
{
    int t;

    t = (int)(GetTickCount() - g_pipeAnimT0);
    if (g_pipeAnimIdx >= 0 && t >= GT_PIPE_MS) {
        g_pipeRot[g_pipeAnimIdx] = (unsigned char)((g_pipeRot[g_pipeAnimIdx] + 1) & 3);
        g_pipeAnimIdx = -1;
        pipe_flow();
        if (g_pipeWet[g_br * g_bc - 1]) g_gWin = 1;
        gtk_stop();
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }
    InvalidateRect(hwnd, NULL, FALSE);
}

static void pipe_paint(HDC hdc)
{
    const Skin *s = &SKINS[g_skin];
    static const int bitOf[4] = { 1, 2, 4, 8 };     /* 上 右 下 左 */
    static const int angOf[4] = { 0, 4, 8, 12 };    /* 同上, 以 22.5° 为单位 */
    int i;
    int rr;
    int cc;
    int x;
    int y;
    int cx;
    int cy;
    int d;
    int idx;
    int arm;
    int tw;
    int lenIn;
    int lenOut;
    int er;
    int end;
    int phase;
    unsigned char o;
    HPEN penW;
    HPEN penD;
    HGDIOBJ op;
    COLORREF wetC;
    COLORREF dryC;
    COLORREF wetBg;
    COLORREF wetEdge;
    COLORREF endBg;
    COLORREF pipeBg;

    wetC = cr_of(mix_rgb(s->eye, s->visor, 52));
    dryC = cr_of(mix_rgb(s->visor, s->body, 70));
    wetBg = cr_of(mix_rgb(s->eye, s->body, 16));
    wetEdge = cr_of(mix_rgb(s->eye, s->body, 44));
    endBg = cr_of(mix_rgb(s->core, s->body, 46));
    pipeBg = cr_of(mix_rgb(s->body, 0xFFFFFFFFu, 92));

    tw = g_cell / 4;
    if (tw < GS(6)) tw = GS(6);
    lenIn = g_cell / 2 + GS(3);          /* 跨过格子缝, 和邻格接上 */
    lenOut = g_cell / 2 - GS(4);         /* 朝盘外的只画到格子边, 不出界 */
    er = g_cell / 6;                     /* 出口环的半径 */
    end = g_br * g_bc - 1;
    phase = pipe_anim_phase();

    penW = CreatePen(PS_SOLID, tw, wetC);
    penD = CreatePen(PS_SOLID, tw, dryC);

    g_rr(hdc, g_bx - GS(6), g_by - GS(6), g_bc * g_cell + GS(12), g_br * g_cell + GS(12),
         GS(14), g_c_panel, g_c_line);

    /* 第一遍只铺格子底: 后画的底会盖住前一格伸过来的管, 所以要分两遍 */
    for (i = 0; i < g_br * g_bc; i++) {
        rr = i / g_bc;
        cc = i % g_bc;
        x = g_bx + cc * g_cell;
        y = g_by + rr * g_cell;
        g_rr(hdc, x + GS(2), y + GS(2), g_cell - GS(4), g_cell - GS(4), GS(8),
             (i == end) ? endBg : (g_pipeWet[i] ? wetBg : pipeBg),
             (i == end) ? wetEdge : (g_pipeWet[i] ? wetBg : pipeBg));
    }

    op = SelectObject(hdc, penW);
    for (i = 0; i < g_br * g_bc; i++) {
        rr = i / g_bc;
        cc = i % g_bc;
        x = g_bx + cc * g_cell;
        y = g_by + rr * g_cell;
        cx = x + g_cell / 2;
        cy = y + g_cell / 2;
        o = pipe_open(i);
        /* 管子按角度画: 不管转到哪个方向都是一根等粗的臂, 不会凭空少一截 */
        SelectObject(hdc, g_pipeWet[i] ? penW : penD);
        for (d = 0; d < 4; d++) {
            if (!(o & bitOf[d])) continue;
            idx = angOf[d];
            if (i == g_pipeAnimIdx) idx = (idx + phase) % 16;
            arm = lenIn;
            if (d == 0 && rr == 0) arm = lenOut;
            else if (d == 2 && rr == g_br - 1) arm = lenOut;
            else if (d == 3 && cc == 0) arm = lenOut;
            else if (d == 1 && cc == g_bc - 1) arm = lenOut;
            MoveToEx(hdc, cx, cy, NULL);
            LineTo(hdc, cx + g_dirX[idx] * arm / 100, cy + g_dirY[idx] * arm / 100);
        }
        if (i == end) {
            /* 出口: 空心的环, 一眼看出水要流到这儿 */
            HPEN penE;
            HGDIOBJ o1;
            HGDIOBJ o2;
            penE = CreatePen(PS_SOLID, GS(3), cr_of(s->core));
            o1 = SelectObject(hdc, GetStockObject(HOLLOW_BRUSH));
            o2 = SelectObject(hdc, penE);
            Ellipse(hdc, cx - er * 2, cy - er * 2, cx + er * 2, cy + er * 2);
            SelectObject(hdc, o2);
            SelectObject(hdc, o1);
            DeleteObject(penE);
        }
    }

    /* 水源(0 号格)画一枚水滴 */
    {
        int sr;
        POINT wt[3];
        HBRUSH bs;
        HGDIOBJ obs;
        sr = g_cell / 7;
        if (sr < GS(4)) sr = GS(4);
        bs = CreateSolidBrush(g_pipeWet[0] ? cr_of(mix_rgb(s->eye, 0xFFFFFFFFu, 40))
                                          : cr_of(mix_rgb(s->eye, s->visor, 20)));
        obs = SelectObject(hdc, bs);
        wt[0].x = g_bx + g_cell / 2;
        wt[0].y = g_by + g_cell / 2 - sr;
        wt[1].x = g_bx + g_cell / 2 - sr / 2;
        wt[1].y = g_by + g_cell / 2 - sr / 4;
        wt[2].x = g_bx + g_cell / 2 + sr / 2;
        wt[2].y = g_by + g_cell / 2 - sr / 4;
        Polygon(hdc, wt, 3);
        Ellipse(hdc, g_bx + g_cell / 2 - sr / 2, g_by + g_cell / 2 - sr / 3,
                g_bx + g_cell / 2 + sr / 2, g_by + g_cell / 2 + sr);
        SelectObject(hdc, obs);
        DeleteObject(bs);
    }

    SelectObject(hdc, op);
    DeleteObject(penW);
    DeleteObject(penD);
}

/* ---- 记忆翻牌 ---- */
static void memo_new(void)
{
    int i;
    int j;
    int t;
    int k;

    k = 0;
    for (i = 0; i < 8; i++) {
        g_memo[k++] = (unsigned char)(i + 1);
        g_memo[k++] = (unsigned char)(i + 1);
    }
    for (i = 15; i > 0; i--) {
        j = rand() % (i + 1);
        t = g_memo[i];
        g_memo[i] = g_memo[j];
        g_memo[j] = (unsigned char)t;
    }
    for (i = 0; i < 16; i++) {
        g_memoUp[i] = 0;
        g_memoDone[i] = 0;
    }
    g_memoA = -1;
    g_memoB = -1;
    g_gMoves = 0;
    g_gWin = 0;
}

static void memo_check(void)
{
    int i;
    for (i = 0; i < 16; i++) if (!g_memoDone[i]) return;
    g_gWin = 1;
}

static void memo_click(HWND hwnd, int r, int c)
{
    int k;

    if (g_memoB >= 0) return;                 /* 等这一对翻回去 */
    k = r * 4 + c;
    if (g_memoUp[k]) return;
    g_memoUp[k] = 1;
    g_gMoves++;
    if (g_memoA < 0) {
        g_memoA = k;
    } else if (g_memo[g_memoA] == g_memo[k]) {
        g_memoDone[g_memoA] = 1;
        g_memoDone[k] = 1;
        g_memoA = -1;
        memo_check();
    } else {
        g_memoB = k;
        SetTimer(hwnd, GT_MEMO, 520, NULL);
    }
    InvalidateRect(hwnd, NULL, FALSE);
}

static void memo_timer(HWND hwnd)
{
    KillTimer(hwnd, GT_MEMO);
    if (g_memoB >= 0) {
        if (g_memoA >= 0) g_memoUp[g_memoA] = 0;
        g_memoUp[g_memoB] = 0;
        g_memoA = -1;
        g_memoB = -1;
        InvalidateRect(hwnd, NULL, FALSE);
    }
}

static void memo_paint(HDC hdc)
{
    const Skin *s = &SKINS[g_skin];
    int i;
    int j;
    int k;
    int x;
    int y;
    char buf[8];
    COLORREF back;
    COLORREF backEdge;
    COLORREF face;
    COLORREF faceEdge;
    COLORREF numC;
    COLORREF doneC;

    back = cr_of(mix_rgb(s->body, s->eye, 34));
    backEdge = cr_of(s->outline);
    face = cr_of(mix_rgb(s->body, 0xFFFFFFFFu, 88));
    faceEdge = cr_of(s->outline);
    numC = cr_of(s->visor);
    doneC = cr_of(mix_rgb(s->eye, s->visor, 30));

    g_rr(hdc, g_bx - GS(6), g_by - GS(6), g_bc * g_cell + GS(12), g_br * g_cell + GS(12),
         GS(14), g_c_panel, g_c_line);
    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++) {
            k = i * 4 + j;
            x = g_bx + j * g_cell;
            y = g_by + i * g_cell;
            if (!g_memoUp[k]) {
                g_rr(hdc, x + GS(3), y + GS(3), g_cell - GS(6), g_cell - GS(6), GS(9),
                     back, backEdge);
                /* 背面就是它自己的脸: 壳体 + 深屏 + 两粒眼, 缩到卡片大小 */
                {
                    HBRUSH br6;
                    HGDIOBJ ob6;
                    int w2;
                    int h2;
                    int px2;
                    int py2;
                    int er2;
                    w2 = g_cell * 46 / 76;
                    h2 = w2 * 5 / 9;
                    px2 = x + (g_cell - w2) / 2;
                    py2 = y + (g_cell - h2) / 2;
                    g_rr(hdc, px2, py2, w2, h2, h2 / 3, cr_of(s->body), cr_of(s->outline));
                    g_rr(hdc, px2 + w2 / 8, py2 + h2 / 4, w2 - w2 / 4, h2 / 2, h2 / 5,
                         cr_of(s->visor), cr_of(s->visor));
                    er2 = h2 / 6;
                    if (er2 < GS(2)) er2 = GS(2);
                    br6 = CreateSolidBrush(cr_of(s->eye));
                    ob6 = SelectObject(hdc, br6);
                    Ellipse(hdc, px2 + w2 / 3 - er2, py2 + h2 / 2 - er2,
                            px2 + w2 / 3 + er2, py2 + h2 / 2 + er2);
                    Ellipse(hdc, px2 + w2 - w2 / 3 - er2, py2 + h2 / 2 - er2,
                            px2 + w2 - w2 / 3 + er2, py2 + h2 / 2 + er2);
                    SelectObject(hdc, ob6);
                    DeleteObject(br6);
                }
            } else {
                COLORREF fc;
                fc = g_memoDone[k] ? doneC : face;
                g_rr(hdc, x + GS(3), y + GS(3), g_cell - GS(6), g_cell - GS(6), GS(9),
                     fc, g_memoDone[k] ? doneC : faceEdge);
                sprintf(buf, "%d", g_memo[k]);
                g_txt(hdc, buf, x, y, g_cell, g_cell, g_gFontBig, numC,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
        }
}

/* ---- 扫雷 9x9 / 10 雷 ---- */
static int mine_adj(int k)
{
    int n;
    int rr;
    int cc;
    int dr;
    int dc;

    n = 0;
    rr = k / g_mineC;
    cc = k % g_mineC;
    for (dr = -1; dr <= 1; dr++)
        for (dc = -1; dc <= 1; dc++) {
            int nr;
            int nc;
            if (!dr && !dc) continue;
            nr = rr + dr;
            nc = cc + dc;
            if (nr < 0 || nr >= g_mineR || nc < 0 || nc >= g_mineC) continue;
            if (g_mine[nr * g_mineC + nc]) n++;
        }
    return n;
}

static void mine_new(void)
{
    int i;
    for (i = 0; i < MINE_MAX; i++) {
        g_mine[i] = 0;
        g_mineUp[i] = 0;
        g_mineFlag[i] = 0;
    }
    g_mineChordHold = 0;
    g_mineFirst = 1;
    g_mineOver = 0;
    g_gMoves = 0;
    g_gWin = 0;
}

static void mine_place(int safe)
{
    int i;
    int n;
    int k;

    for (i = 0; i < MINE_MAX; i++) g_mine[i] = 0;
    n = 0;
    while (n < g_mineN) {
        k = rand() % (g_mineR * g_mineC);
        if (g_mine[k]) continue;
        if (k == safe) continue;
        /* 首点周围 3×3 不放雷, 开局必定是一块空的 */
        if (abs(k / g_mineC - safe / g_mineC) <= 1 &&
            abs(k % g_mineC - safe % g_mineC) <= 1) continue;
        g_mine[k] = 1;
        n++;
    }
    g_mineFirst = 0;
}

static void mine_won(void)
{
    int i;
    for (i = 0; i < g_mineR * g_mineC; i++) if (!g_mine[i] && !g_mineUp[i]) return;
    g_gWin = 1;
}

static void mine_reveal(int k)
{
    int i;
    int changed;
    int dr;
    int dc;

    if (g_mineOver || g_gWin) return;
    if (g_mineFlag[k] || g_mineUp[k]) return;
    if (g_mineFirst) mine_place(k);
    if (g_mine[k]) {
        g_mineUp[k] = 1;
        g_mineOver = 1;
        return;
    }
    g_mineUp[k] = 1;
    g_gMoves++;
    if (mine_adj(k)) {
        mine_won();
        return;
    }
    /* 空白区扩散: 只要某格挨着一个"已开且邻雷为 0"的格子, 就一起开.
       不用递归也不用栈: 9x9 最多 81 轮, 比维护显式栈更省事 */
    do {
        changed = 0;
        for (i = 0; i < g_mineR * g_mineC; i++) {
            if (g_mineUp[i] || g_mineFlag[i] || g_mine[i]) continue;
            for (dr = -1; dr <= 1 && !changed; dr++)
                for (dc = -1; dc <= 1 && !changed; dc++) {
                    int nr;
                    int nc;
                    int nb;
                    if (!dr && !dc) continue;
                    nr = i / g_mineC + dr;
                    nc = i % g_mineC + dc;
                    if (nr < 0 || nr >= g_mineR || nc < 0 || nc >= g_mineC) continue;
                    nb = nr * g_mineC + nc;
                    if (g_mineUp[nb] && mine_adj(nb) == 0) {
                        g_mineUp[i] = 1;
                        changed = 1;
                    }
                }
        }
    } while (changed);
    mine_won();
}

/* 左右键同按: 已开的数字格, 周围插够旗就把剩下的一起翻开(原 winmine 的快翻) */
static int mine_flag_count(void)
{
    int i;
    int n;
    n = 0;
    for (i = 0; i < g_mineR * g_mineC; i++) if (g_mineFlag[i]) n++;
    return n;
}

static void mine_chord(int k)
{
    int n;
    int f;
    int rr;
    int cc;
    int dr;
    int dc;

    if (g_mineFirst || !g_mineUp[k]) return;
    n = mine_adj(k);
    if (!n) return;
    rr = k / g_mineC;
    cc = k % g_mineC;
    f = 0;
    for (dr = -1; dr <= 1; dr++)
        for (dc = -1; dc <= 1; dc++) {
            int nr;
            int nc;
            if (!dr && !dc) continue;
            nr = rr + dr;
            nc = cc + dc;
            if (nr < 0 || nr >= g_mineR || nc < 0 || nc >= g_mineC) continue;
            if (g_mineFlag[nr * g_mineC + nc]) f++;
        }
    if (f != n) return;                /* 旗插得不对就不翻, 免得白送一条命 */
    for (dr = -1; dr <= 1; dr++)
        for (dc = -1; dc <= 1; dc++) {
            int nr;
            int nc;
            int nb;
            if (!dr && !dc) continue;
            nr = rr + dr;
            nc = cc + dc;
            if (nr < 0 || nr >= g_mineR || nc < 0 || nc >= g_mineC) continue;
            nb = nr * g_mineC + nc;
            if (g_mineUp[nb] || g_mineFlag[nb]) continue;
            mine_reveal(nb);
            if (g_mineOver) return;
        }
}

static void mine_paint(HDC hdc)
{
    const Skin *s = &SKINS[g_skin];
    int i;
    int j;
    int k;
    int x;
    int y;
    int n;
    char buf[8];
    COLORREF closedC;
    COLORREF openC;
    COLORREF edgeC;
    COLORREF numC;
    COLORREF mineC;
    COLORREF flagC;
    HBRUSH brClosed;
    HBRUSH brOpen;
    HPEN pnClosed;
    HPEN pnOpen;

    closedC = cr_of(mix_rgb(s->body, s->eye, 46));
    openC = cr_of(mix_rgb(s->body, 0xFFFFFFFFu, 92));
    edgeC = cr_of(s->outline);
    numC = cr_of(s->visor);
    mineC = cr_of(mix_rgb(s->visor, s->eye, 24));
    flagC = cr_of(s->ant);

    /* 480 个格子, 每格再 CreateSolidBrush/CreatePen 一次就要上千次建删,
       重绘会拖到几十毫秒; 这里只建两套, 循环里换来换去 */
    brClosed = CreateSolidBrush(closedC);
    brOpen = CreateSolidBrush(openC);
    pnClosed = CreatePen(PS_SOLID, 1, edgeC);
    pnOpen = CreatePen(PS_SOLID, 1, openC);

    g_rr(hdc, g_bx - GS(6), g_by - GS(6), g_bc * g_cell + GS(12), g_br * g_cell + GS(12),
         GS(14), g_c_panel, g_c_line);
    for (i = 0; i < g_mineR; i++)
        for (j = 0; j < g_mineC; j++) {
            k = i * g_mineC + j;
            x = g_bx + j * g_cell;
            y = g_by + i * g_cell;
            n = mine_adj(k);
            if (!g_mineUp[k]) {
                SelectObject(hdc, brClosed);
                SelectObject(hdc, pnClosed);
                RoundRect(hdc, x + GS(2), y + GS(2), x + g_cell - GS(2), y + g_cell - GS(2),
                          GS(4), GS(4));
                if (g_mineFlag[k]) {
                    POINT p[3];
                    int cx;
                    int cy;
                    int r2;
                    HBRUSH br7;
                    HGDIOBJ ob7;
                    cx = x + g_cell / 2;
                    cy = y + g_cell / 2;
                    r2 = g_cell / 5;
                    if (r2 < GS(2)) r2 = GS(2);
                    p[0].x = cx;
                    p[0].y = cy - r2;
                    p[1].x = cx - r2;
                    p[1].y = cy + r2;
                    p[2].x = cx + r2;
                    p[2].y = cy + r2;
                    br7 = CreateSolidBrush(flagC);
                    ob7 = SelectObject(hdc, br7);
                    Polygon(hdc, p, 3);
                    SelectObject(hdc, ob7);
                    DeleteObject(br7);
                }
                continue;
            }
            SelectObject(hdc, brOpen);
            SelectObject(hdc, pnOpen);
            RoundRect(hdc, x + GS(2), y + GS(2), x + g_cell - GS(2), y + g_cell - GS(2),
                      GS(4), GS(4));
            if (g_mine[k]) {
                HBRUSH br8;
                HGDIOBJ ob8;
                int r3;
                r3 = g_cell / 4;
                br8 = CreateSolidBrush(mineC);
                ob8 = SelectObject(hdc, br8);
                Ellipse(hdc, x + g_cell / 2 - r3, y + g_cell / 2 - r3,
                        x + g_cell / 2 + r3, y + g_cell / 2 + r3);
                SelectObject(hdc, ob8);
                DeleteObject(br8);
            } else if (n) {
                sprintf(buf, "%d", n);
                g_txt(hdc, buf, x, y, g_cell, g_cell, g_gFont, numC,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
        }
    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    SelectObject(hdc, GetStockObject(NULL_PEN));
    DeleteObject(brClosed);
    DeleteObject(brOpen);
    DeleteObject(pnClosed);
    DeleteObject(pnOpen);
}

/* ==================== 挪车: 8×8 停车场 + 出口门, 车能前后推 ====================
   车只能沿自己的轴滑动, 前后都行; 但只有车头/车尾正对着"门"(围墙上的缺口),
   并且这条车道一路通到边界, 才能整辆开出去. 全部车开走才算过关.

   点一下车: 能出门就出门(先看车头, 再看车尾), 出不去就朝空得多的一侧挪到底(给别的车让路).
   方向键: 和车轴同向时挪一格(细调), 不同向就换选中; 空格/回车 = 开走; Z/退格 = 撤销一步.

   门是关卡数据的一部分: 32 位, bit0-7 北(列c) / 8-15 南(列c) / 16-23 西(行r) / 24-31 东(行r).
   关卡由离线脚本随机塞车 + 带门规则 A* 验"最少步数", 注释里是参考步数. */
#define RUSH_N 8
#define RUSH_LV_COUNT 21
#define RUSH_MAX 24
#define GT_RUSH 8              /* 滑行动画(挂在 WM_APP+8 的 ticker 分派上) */
#define GT_RUSH_MS 18
#define GT_RUSH_BLK 7          /* 想动却动不了时红框闪一下 */

typedef struct { signed char x, y, len, dir; unsigned char out; } RushCar;

static const char *RUSH_LV[RUSH_LV_COUNT] = {
    /*  1: 12 辆, 参考 14 步(要挪车 2 次) */ "2,0,3,1;0,1,2,3;2,3,3,1;0,3,3,1;6,0,2,1;4,4,2,3;4,7,2,3;6,4,2,3;3,1,3,3;0,6,2,1;1,7,2,3;6,5,2,1",
    /*  2: 12 辆, 参考 13 步(要挪车 1 次) */ "4,3,2,1;6,4,2,3;4,2,2,3;4,0,2,1;1,6,3,3;4,5,3,1;1,4,2,3;6,2,2,1;6,5,2,1;0,4,2,1;0,2,2,3;0,0,2,1",
    /*  3: 12 辆, 参考 12 步(要挪车 0 次) */ "7,4,2,1;1,2,3,1;7,1,3,1;1,0,2,1;1,5,2,1;2,5,2,3;2,7,3,3;0,7,2,3;2,0,3,3;4,5,3,3;5,2,2,1;5,7,3,3",
    /*  4: 14 辆, 参考 15 步(要挪车 1 次) */ "4,5,3,1;2,5,3,1;0,4,2,3;1,1,2,3;5,1,2,3;0,5,2,1;5,7,3,3;2,2,3,1;4,0,2,1;6,4,2,3;4,3,2,1;0,0,2,1;0,2,2,1;0,7,2,3",
    /*  5: 13 辆, 参考 15 步(要挪车 2 次) */ "0,7,2,3;2,7,2,3;4,1,3,1;0,4,2,1;4,0,2,3;1,0,2,3;6,5,3,1;4,6,2,1;0,0,3,1;6,0,2,1;4,5,2,3;6,3,2,1;1,5,3,3",
    /*  6: 13 辆, 参考 14 步(要挪车 1 次) */ "5,4,2,1;0,5,3,3;6,7,2,3;2,7,3,3;2,1,2,3;1,1,3,1;6,5,2,3;5,1,3,3;1,6,2,1;3,5,2,1;5,6,2,1;3,3,2,1;5,2,2,1",
    /*  7: 14 辆, 参考 15 步(要挪车 1 次) */ "6,4,2,1;6,6,2,1;6,3,2,3;2,5,3,1;2,1,2,1;4,2,2,1;2,3,2,1;3,5,2,3;0,5,2,3;6,0,2,1;0,3,2,3;3,1,3,3;4,6,2,1;0,1,2,3",
    /*  8: 15 辆, 参考 16 步(要挪车 1 次) */ "3,0,2,3;4,3,2,1;0,7,2,3;5,0,3,3;6,2,2,1;6,5,3,1;4,1,2,1;0,5,2,1;0,0,2,1;4,7,2,3;1,2,2,3;0,3,2,1;2,7,2,3;1,0,2,3;4,5,2,1",
    /*  9: 15 辆, 参考 17 步(要挪车 2 次) */ "7,2,2,1;5,2,3,1;5,0,2,1;1,6,2,1;1,3,3,1;7,5,3,1;0,2,2,3;3,7,2,3;5,5,2,1;6,4,2,3;2,4,2,3;7,0,2,1;2,2,2,3;1,0,2,1;5,7,2,3",
    /* 10: 14 辆, 参考 18 步(要挪车 4 次) */ "3,7,2,3;5,0,2,1;7,6,2,1;1,3,3,1;2,1,3,3;7,2,2,1;4,5,3,3;5,2,2,1;2,5,2,3;6,1,2,3;1,0,2,1;7,4,2,1;1,7,2,3;5,7,2,3",
    /* 11: 15 辆, 参考 16 步(要挪车 1 次) */ "6,4,2,3;0,0,3,1;5,6,2,1;2,4,2,1;4,4,2,3;0,4,2,1;2,0,2,1;1,7,3,3;5,0,2,1;6,1,2,3;5,2,2,1;3,1,2,3;2,2,2,1;6,7,2,3;0,6,2,1",
    /* 12: 15 辆, 参考 16 步(要挪车 1 次) */ "5,4,3,3;6,7,2,3;1,5,2,1;0,7,2,3;7,5,2,1;7,0,3,1;3,4,2,3;3,0,2,3;1,2,2,1;5,5,3,1;1,0,2,1;3,7,2,3;1,4,2,3;5,1,2,1;5,0,2,3",
    /* 13: 15 辆, 参考 15 步(要挪车 0 次) */ "3,4,2,3;5,2,3,3;5,0,2,3;1,2,3,3;3,0,2,3;0,0,2,3;7,4,2,1;0,4,3,3;7,6,2,1;0,2,2,1;0,6,2,1;5,4,2,3;2,5,2,1;2,0,2,1;7,0,2,1",
    /* 14: 16 辆, 参考 17 步(要挪车 1 次) */ "0,5,2,3;4,6,2,1;2,0,2,1;5,7,2,3;7,1,2,1;7,3,3,1;1,7,3,3;7,6,2,1;4,3,3,1;5,5,2,3;4,1,2,1;0,0,2,3;6,0,2,3;2,4,2,1;3,0,2,3;2,2,2,1",
    /* 15: 15 辆, 参考 17 步(要挪车 2 次) */ "1,4,3,3;2,5,2,1;0,1,2,1;3,0,2,3;3,6,3,3;0,0,2,3;0,5,2,1;5,2,2,1;6,4,2,3;2,0,2,1;5,0,2,3;0,3,2,1;5,4,2,1;6,6,2,3;2,2,2,1",
    /* 16: 15 辆, 参考 16 步(要挪车 1 次) */ "0,1,2,1;0,5,2,1;1,6,2,3;2,1,2,1;2,3,2,1;4,2,2,1;5,6,3,3;4,6,2,1;0,0,2,3;4,0,2,3;6,0,2,3;6,4,2,3;2,0,2,3;3,4,2,3;0,4,2,3",
    /* 17: 15 辆, 参考 15 步(要挪车 0 次) */ "0,3,2,3;3,7,2,3;6,3,2,3;7,5,3,1;1,0,2,1;3,0,3,3;5,7,2,3;3,1,2,1;7,1,2,1;0,7,2,3;3,3,2,1;4,3,2,3;3,5,2,1;1,4,3,1;6,0,2,3",
    /* 18: 16 辆, 参考 18 步(要挪车 2 次) */ "2,4,2,1;7,0,2,1;7,6,2,1;5,1,2,3;0,3,2,1;5,3,2,3;0,1,2,3;2,2,2,1;7,2,2,1;0,5,3,1;2,0,2,1;2,7,3,3;3,1,2,3;3,3,2,3;7,4,2,1;5,7,2,3",
    /* 19: 16 辆, 参考 16 步(要挪车 0 次) */ "7,3,2,1;4,1,2,1;1,4,2,1;6,0,2,3;7,1,2,1;1,2,2,1;5,3,2,3;5,5,2,3;3,5,2,3;7,5,2,1;4,3,2,1;0,0,2,3;1,6,2,1;3,0,3,3;4,6,2,1;2,3,2,3",
    /* 20: 16 辆, 参考 16 步(要挪车 0 次) */ "4,4,3,1;4,1,2,1;0,0,2,3;5,5,3,3;0,5,2,3;2,0,3,3;2,6,2,1;3,3,2,3;1,3,2,3;0,3,2,1;0,6,2,1;2,1,2,1;5,3,2,3;5,0,3,3;2,5,2,3;0,1,2,1",
    /* 21: 16 辆, 参考 17 步(要挪车 1 次) */ "0,3,3,3;7,5,2,1;4,5,2,3;0,4,2,1;5,7,3,3;7,2,2,1;3,6,2,1;3,3,2,3;1,7,2,3;0,0,3,1;3,4,2,1;3,0,2,1;0,6,2,1;5,3,2,3;7,0,2,1;1,5,2,3",
};

static const unsigned RUSH_GATE[RUSH_LV_COUNT] = {
    0x12804401u,    /*  1: 12 辆 */
    0x04505001u,    /*  2: 12 辆 */
    0xA0012280u,    /*  3: 12 辆 */
    0x80120114u,    /*  4: 14 辆 */
    0x80214110u,    /*  5: 13 辆 */
    0x20822208u,    /*  6: 13 辆 */
    0x02284410u,    /*  7: 14 辆 */
    0x80051140u,    /*  8: 15 辆 */
    0x84102280u,    /*  9: 15 辆 */
    0x80222280u,    /* 10: 14 辆 */
    0x82100520u,    /* 11: 15 辆 */
    0x90018220u,    /* 12: 15 辆 */
    0x00150580u,    /* 13: 15 辆 */
    0xA0011480u,    /* 14: 16 辆 */
    0x11402104u,    /* 15: 15 辆 */
    0x40110411u,    /* 16: 15 辆 */
    0x0980008Au,    /* 17: 15 辆 */
    0x02888401u,    /* 18: 16 辆 */
    0x00298210u,    /* 19: 16 辆 */
    0x08211500u,    /* 20: 16 辆 */
    0x28808801u,    /* 21: 16 辆 */
};

/* 每关一条已验证可行的解法(车号,带符号平移格数), 只给 --gametest 回放用 */
static const char *RUSH_SOL[RUSH_LV_COUNT] = {
    "7,2;5,4;11,3;4,8;8,5;3,-1;9,-1;10,-3;2,5;0,8;1,8;3,-5;6,-6;9,-7",
    "4,-4;5,3;0,5;8,3;11,-2;1,-2;7,6;2,4;10,8;9,-6;6,-3;1,-6;3,8",
    "2,-4;0,-6;9,4;5,6;11,3;6,6;7,8;4,3;1,6;3,8;8,-5;10,6",
    "2,-2;6,3;8,-2;10,-5;0,-8;3,2;7,-5;1,-8;9,-8;13,8;5,3;12,6;11,8;3,-5;4,-7",
    "6,3;11,5;9,8;8,1;5,-3;4,-6;2,-4;10,1;7,-8;1,6;0,8;3,4;8,7;12,-4;10,-7",
    "6,2;8,2;3,-5;10,2;0,4;2,-8;12,6;5,1;4,-4;7,-8;11,-5;9,-7;1,8;5,6",
    "1,2;0,4;3,3;6,5;4,7;8,-2;7,-5;10,-2;5,2;2,-8;9,8;11,5;5,-6;12,-8;13,8",
    "10,-3;5,-1;9,4;12,6;2,8;7,3;11,5;8,8;13,-3;0,-5;3,-8;4,-4;5,-7;14,3;1,5;6,7",
    "3,2;4,5;10,-4;11,-2;0,-4;7,-2;14,-2;8,3;1,6;2,8;9,-8;5,-8;12,6;6,8;14,5;7,7;13,8",
    "3,-1;8,-4;6,-7;7,2;1,2;9,-1;5,-4;11,-6;2,-8;13,3;0,5;7,4;1,6;12,7;3,6;10,8;4,-5;9,-7",
    "8,-2;9,2;10,-4;11,5;13,2;14,2;5,4;1,8;2,-1;7,7;3,4;4,-6;0,-8;2,-7;12,6;6,8",
    "0,3;1,2;4,3;5,8;6,5;12,7;9,-1;11,5;3,8;2,3;8,6;10,8;7,-5;14,-7;13,-3;9,-7",
    "5,-2;7,-3;0,-5;10,2;9,6;3,-4;1,-8;11,-7;12,3;13,8;4,-5;2,-7;14,-2;6,-6;8,-8",
    "1,2;8,5;10,7;11,-2;12,-1;4,-3;5,-6;7,-8;3,3;6,7;9,3;13,4;0,8;15,6;2,8;14,-5;12,-7",
    "6,3;8,2;9,-2;10,3;3,5;5,8;11,5;2,7;14,-4;7,-2;12,-2;0,7;1,-7;4,-6;12,6;7,8;13,-8",
    "6,3;8,-2;0,-3;12,-4;9,-6;5,-4;10,-8;14,-2;1,-7;2,-1;4,5;3,7;13,-5;7,-8;2,8;11,-8",
    "2,2;4,-2;9,-2;1,-5;6,-7;11,4;14,2;5,5;7,-3;8,-3;3,-8;10,-5;0,8;12,-7;13,-7",
    "2,2;14,4;8,6;1,8;3,3;12,5;4,-1;9,-1;11,-5;0,4;7,6;10,8;6,8;4,-4;9,-7;13,-5;5,-7;15,-7",
    "9,3;0,5;4,7;11,-2;12,2;2,4;5,6;8,-5;7,-7;13,-6;1,-3;3,-8;10,-5;14,-8;15,-4;6,-7",
    "0,4;2,-2;4,-2;5,-5;6,2;10,2;9,5;12,3;7,5;1,7;8,7;13,-8;14,-4;3,-8;11,7;15,7",
    "6,2;9,-3;10,4;4,-1;1,3;2,4;5,6;13,3;7,5;0,8;3,-6;11,8;12,-8;8,-3;4,-7;14,8;15,7",
};

static RushCar g_ruCar[RUSH_MAX];
static RushCar g_ruUndoCar[RUSH_MAX];   /* 一步撤销用的快照 */
static int g_ruN = 0;
static int g_ruLv = 0;
static int g_ruSel = -1;
static int g_ruOut = 0;        /* 已经开走几辆 */
static int g_ruAnim = -1;      /* 正在滑动的车, -1 = 空闲 */
static int g_ruAnimLeft = 0;   /* 还要滑几格(带符号, 0 = 停) */
static int g_ruBlock = -1;     /* 刚被挡住的车 */
static unsigned char g_ruCan[RUSH_MAX];   /* 0 动不了 / 1 能挪 / 2 能出门 */
static signed char g_ruCanD[RUSH_MAX];    /* 能出门的方向 */
static int g_ruUndoOut = 0;
static int g_ruUndoMv = 0;
static int g_ruUndoOk = 0;
static DWORD g_ruBlockT = 0;
static void ru_refresh_can(void);

/* 门: side 0北 1南 2西 3东 */
static int ru_gate(int side, int idx)
{
    return (int)((RUSH_GATE[g_ruLv] >> (side * 8 + idx)) & 1u);
}

/* 第 i 辆车(沿轴)平移 shift 格后, 它的第 k 格在哪. x/y 一律是"最小那个坐标" */
static void ru_cellof(int i, int shift, int k, int *pr, int *pc)
{
    RushCar *car;

    car = &g_ruCar[i];
    if (car->dir >= 2) {                 /* 横放: 占 (y, x .. x+len-1) */
        *pc = car->x + shift + k;
        *pr = car->y;
    } else {                             /* 竖放: 占 (y .. y+len-1, x) */
        *pc = car->x;
        *pr = car->y + shift + k;
    }
}

static int ru_car_at(int r, int c)
{
    int i;
    int k;
    int rr;
    int cc;

    for (i = 0; i < g_ruN; i++) {
        if (g_ruCar[i].out) continue;
        for (k = 0; k < g_ruCar[i].len; k++) {
            ru_cellof(i, 0, k, &rr, &cc);
            if (rr == r && cc == c) return i;
        }
    }
    return -1;
}

/* 平移 shift 格后会不会压到别的车 */
static int ru_hit(int i, int shift)
{
    int k;
    int r;
    int c;
    int j;

    for (k = 0; k < g_ruCar[i].len; k++) {
        ru_cellof(i, shift, k, &r, &c);
        if (r < 0 || r >= RUSH_N || c < 0 || c >= RUSH_N) continue;
        j = ru_car_at(r, c);
        if (j >= 0 && j != i) return 1;
    }
    return 0;
}

/* 场内最多还能平移几格(d 带符号, 不撞不出界) */
static int ru_room(int i, int d)
{
    int n;
    int k;
    int r;
    int c;

    for (n = 1; n <= RUSH_N; n++) {
        for (k = 0; k < g_ruCar[i].len; k++) {
            ru_cellof(i, d * n, k, &r, &c);
            if (r < 0 || r >= RUSH_N || c < 0 || c >= RUSH_N) return n - 1;
        }
        if (ru_hit(i, d * n)) return n - 1;
    }
    return RUSH_N;
}

/* 沿 d 方向能不能整辆开出去: 返回要滑的格数(带符号), 0 = 不行 */
static int ru_exit_shift(int i, int d)
{
    RushCar *car;
    int side;
    int idx;
    int k;
    int r;
    int c;
    int need;

    car = &g_ruCar[i];
    if (car->dir >= 2) {
        side = (d > 0) ? 3 : 2;          /* 东 / 西 */
        idx = car->y;
    } else {
        side = (d > 0) ? 1 : 0;          /* 南 / 北 */
        idx = car->x;
    }
    if (!ru_gate(side, idx)) return 0;
    /* 车头到边界这一路必须空 */
    for (k = 0; k < RUSH_N; k++) {
        if (car->dir >= 2) {
            r = car->y;
            c = (d > 0) ? (car->x + car->len + k) : (car->x - 1 - k);
        } else {
            c = car->x;
            r = (d > 0) ? (car->y + car->len + k) : (car->y - 1 - k);
        }
        if (c < 0 || c >= RUSH_N || r < 0 || r >= RUSH_N) break;
        if (ru_car_at(r, c) >= 0) return 0;
    }
    if (car->dir >= 2) need = (d > 0) ? (RUSH_N - car->x) : (car->x + car->len);
    else               need = (d > 0) ? (RUSH_N - car->y) : (car->y + car->len);
    return (d > 0) ? need : -need;
}

/* 沿轴平移 n 格(带符号); 整辆出场就记成"已开走" */
static void ru_shift(int i, int n)
{
    RushCar *car;
    int k;
    int r;
    int c;
    int in;

    car = &g_ruCar[i];
    if (car->dir >= 2) car->x = (signed char)(car->x + n);
    else               car->y = (signed char)(car->y + n);
    in = 0;
    for (k = 0; k < car->len; k++) {
        ru_cellof(i, 0, k, &r, &c);
        if (r >= 0 && r < RUSH_N && c >= 0 && c < RUSH_N) in = 1;
    }
    if (in) return;
    car->out = 1;
    g_ruOut++;
    if (g_ruSel == i) g_ruSel = -1;
    if (g_ruOut >= g_ruN) g_gWin = 1;
}

static void ru_snap(void)
{
    int i;

    for (i = 0; i < g_ruN; i++) g_ruUndoCar[i] = g_ruCar[i];
    g_ruUndoOut = g_ruOut;
    g_ruUndoMv = g_gMoves;
    g_ruUndoOk = 1;
}

static void rush_new(int lv)
{
    const char *p;
    int n;

    g_ruN = 0;
    g_ruOut = 0;
    g_ruSel = -1;
    g_ruAnim = -1;
    g_ruAnimLeft = 0;
    g_ruBlock = -1;
    g_ruUndoOk = 0;
    g_gWin = 0;
    g_gMoves = 0;
    g_gScore = 0;
    if (lv < 0) lv = 0;
    if (lv >= RUSH_LV_COUNT) lv = RUSH_LV_COUNT - 1;
    g_ruLv = lv;
    p = RUSH_LV[lv];
    while (*p && g_ruN < RUSH_MAX) {
        int v[4];
        int k;
        for (k = 0; k < 4; k++) {
            v[k] = 0;
            while (*p >= '0' && *p <= '9') { v[k] = v[k] * 10 + (*p - '0'); p++; }
            if (*p == ',' || *p == ';') p++;
        }
        n = g_ruN;
        g_ruCar[n].x = (signed char)v[0];
        g_ruCar[n].y = (signed char)v[1];
        g_ruCar[n].len = (signed char)v[2];
        g_ruCar[n].dir = (signed char)(v[3] & 3);
        g_ruCar[n].out = 0;
        g_ruN++;
    }
    ru_refresh_can();
}

static void ru_block_flash(HWND hwnd, int i)
{
    g_ruBlock = i;
    g_ruBlockT = GetTickCount();
    if (hwnd) SetTimer(hwnd, GT_RUSH_BLK, 260, NULL);
}

/* 开第 i 辆车: 能出门就出门, 出不去就挪到空得多的一侧; 都动不了红框闪一下 */
static void ru_go(HWND hwnd, int i)
{
    int d;
    int n;
    int r1;
    int r2;

    if (i < 0 || i >= g_ruN || g_ruCar[i].out) return;
    g_ruSel = i;
    d = (g_ruCar[i].dir == 0 || g_ruCar[i].dir == 2) ? -1 : 1;   /* 车头方向 */
    n = ru_exit_shift(i, d);
    if (!n) n = ru_exit_shift(i, -d);
    if (!n) {
        r1 = ru_room(i, 1);
        r2 = ru_room(i, -1);
        if (r1 <= 0 && r2 <= 0) { ru_block_flash(hwnd, i); return; }
        n = (r1 >= r2) ? r1 : -r2;
    }
    ru_snap();
    g_gMoves++;
    if (!hwnd) {                        /* 自测: 直接到位 */
        ru_shift(i, n);
        ru_refresh_can();
        return;
    }
    g_ruAnim = i;
    g_ruAnimLeft = n;
    gtk_start(hwnd, GT_RUSH_MS, GT_RUSH);
}

/* 键盘细调: 朝 d 方向挪一格; 若这一侧正好能出门就整辆开走 */
static void ru_push(HWND hwnd, int i, int d)
{
    int n;

    if (i < 0 || i >= g_ruN || g_ruCar[i].out) return;
    g_ruSel = i;
    n = ru_exit_shift(i, d);
    if (!n) {
        if (ru_room(i, d) <= 0) { ru_block_flash(hwnd, i); return; }
        n = d;
    }
    ru_snap();
    g_gMoves++;
    if (!hwnd) {
        ru_shift(i, n);
        ru_refresh_can();
        return;
    }
    g_ruAnim = i;
    g_ruAnimLeft = n;
    gtk_start(hwnd, GT_RUSH_MS, GT_RUSH);
}

/* 滑行 tick: 一格一拍, 走到位或整辆出场就停 */
static void ru_anim_step(HWND hwnd)
{
    int s;

    if (g_ruAnim < 0 || g_ruAnim >= g_ruN) {
        gtk_stop();
        return;
    }
    s = (g_ruAnimLeft > 0) ? 1 : -1;
    ru_shift(g_ruAnim, s);
    g_ruAnimLeft -= s;
    if (g_ruCar[g_ruAnim].out || g_ruAnimLeft == 0) {
        g_ruAnim = -1;
        g_ruAnimLeft = 0;
        gtk_stop();
    }
    ru_refresh_can();
    if (hwnd) InvalidateRect(hwnd, NULL, FALSE);
}

static void rush_click(HWND hwnd, int r, int c)
{
    if (g_gWin || g_ruAnim >= 0) return;
    ru_go(hwnd, ru_car_at(r, c));
}

/* 方向键: 和选中车的轴同向 -> 挪一格; 否则换选中 */
static void rush_key(HWND hwnd, int dir)
{
    int i;
    int k;
    int d;

    if (g_gWin || g_ruAnim >= 0 || g_ruN <= 0) return;
    if (g_ruSel >= 0 && g_ruSel < g_ruN && !g_ruCar[g_ruSel].out) {
        i = g_ruSel;
        d = (dir == 0 || dir == 1) ? -1 : 1;
        if (g_ruCar[i].dir >= 2) {
            if (dir == 0 || dir == 3) { ru_push(hwnd, i, d); return; }
        } else {
            if (dir == 1 || dir == 2) { ru_push(hwnd, i, d); return; }
        }
    }
    for (i = 1; i <= g_ruN; i++) {
        if (dir == 0 || dir == 1) k = (g_ruSel - i + g_ruN * 2) % g_ruN;
        else k = (g_ruSel + i + g_ruN) % g_ruN;
        if (!g_ruCar[k].out) {
            g_ruSel = k;
            return;
        }
    }
}

static void rush_drive(HWND hwnd)
{
    if (g_gWin || g_ruAnim >= 0) return;
    if (g_ruSel < 0) {
        rush_key(hwnd, 3);
        return;
    }
    ru_go(hwnd, g_ruSel);
}

/* 撤销一步: 双向＋门之后点错一下就可能死局, 给一次后悔的机会 */
static void rush_undo(HWND hwnd)
{
    int i;

    if (!g_ruUndoOk || g_ruAnim >= 0) return;
    for (i = 0; i < g_ruN; i++) g_ruCar[i] = g_ruUndoCar[i];
    g_ruOut = g_ruUndoOut;
    g_gMoves = g_ruUndoMv;
    g_gWin = 0;
    g_ruUndoOk = 0;
    g_ruAnim = -1;
    g_ruAnimLeft = 0;
    g_ruSel = -1;
    ru_refresh_can();
    if (hwnd) InvalidateRect(hwnd, NULL, FALSE);
}

/* 重算"哪些车能出门/能挪": 只在开局和每次移动后调一次, 不进逐帧绘制 */
static void ru_refresh_can(void)
{
    int i;
    int d;

    for (i = 0; i < g_ruN; i++) {
        g_ruCan[i] = 0;
        g_ruCanD[i] = 0;
        if (g_ruCar[i].out) continue;
        d = (g_ruCar[i].dir == 0 || g_ruCar[i].dir == 2) ? -1 : 1;
        if (ru_exit_shift(i, d)) { g_ruCan[i] = 2; g_ruCanD[i] = (signed char)d; continue; }
        if (ru_exit_shift(i, -d)) { g_ruCan[i] = 2; g_ruCanD[i] = (signed char)-d; continue; }
        if (ru_room(i, 1) > 0 || ru_room(i, -1) > 0) g_ruCan[i] = 1;
    }
}

/* 实心箭头: ax 0=竖 1=横, sg 指向(+1 下/右, -1 上/左) */
static void ru_chev(HDC hdc, int cx, int cy, int ax, int sg, unsigned col, int s)
{
    POINT tp[3];
    HBRUSH tb;
    HGDIOBJ ot;
    int h2;

    h2 = s / 2 + 1;
    if (ax == 0) {
        tp[0].x = cx - s; tp[0].y = cy - sg * h2;
        tp[1].x = cx + s; tp[1].y = cy - sg * h2;
        tp[2].x = cx;     tp[2].y = cy + sg * s;
    } else {
        tp[0].x = cx - sg * h2; tp[0].y = cy - s;
        tp[1].x = cx - sg * h2; tp[1].y = cy + s;
        tp[2].x = cx + sg * s;  tp[2].y = cy;
    }
    tb = CreateSolidBrush(cr_of(col));
    ot = SelectObject(hdc, tb);
    SelectObject(hdc, GetStockObject(NULL_PEN));
    Polygon(hdc, tp, 3);
    SelectObject(hdc, ot);
    DeleteObject(tb);
}

static void ru_draw_car(HDC hdc, int i, int bx, int by, int cs)
{
    /* 车色一律 0xRRGGBB 再 cr_of(); mix_rgb 吃的是 0xAARRGGBB */
    static const unsigned BODY[7] = {
        0xE0642Eu, 0x38A8A4u, 0xE9B22Cu, 0x8A5CD6u, 0x46A55Cu, 0x3E72B8u, 0xC64B45u
    };
    RushCar *car;
    unsigned base;
    int r0;
    int c0;
    int x;
    int y;
    int w;
    int h;
    int pad;
    int ww;
    int hh;
    int wx;
    int wy;

    car = &g_ruCar[i];
    if (car->out) return;
    base = BODY[i % 7];
    ru_cellof(i, 0, 0, &r0, &c0);
    x = bx + c0 * cs;
    y = by + r0 * cs;
    w = (car->dir >= 2 ? car->len : 1) * cs;
    h = (car->dir >= 2 ? 1 : car->len) * cs;
    pad = GS(3);

    /* 影子 */
    g_rr(hdc, x + pad, y + pad + GS(2), w - pad * 2, h - pad * 2, GS(8),
         cr_of(0xC7B597), cr_of(0xC7B597));
    /* 车身: 选中白边, 刚被挡住红边 */
    if (i == g_ruBlock && (int)(GetTickCount() - g_ruBlockT) < 320)
        g_rr(hdc, x + pad, y + pad, w - pad * 2, h - pad * 2, GS(8),
             cr_of(base), cr_of(0xD23B2Cu));
    else if (i == g_ruSel)
        g_rr(hdc, x + pad, y + pad, w - pad * 2, h - pad * 2, GS(8),
             cr_of(base), cr_of(0xFFFFFFu));
    else
        g_rr(hdc, x + pad, y + pad, w - pad * 2, h - pad * 2, GS(8),
             cr_of(base), cr_of(mix_rgb(base, 0x000000u, 34)));

    /* 车头那侧一块浅蓝挡风玻璃 + 中间一道车顶高光, 朝哪边一眼能看出来 */
    if (car->dir >= 2) {
        ww = GS(14);
        hh = h - pad * 4;
        wy = y + pad * 2;
        wx = (car->dir == 3) ? (x + w - pad - ww) : (x + pad);
        g_rr(hdc, wx, wy, ww, hh, GS(4), cr_of(0xDCEAF6), cr_of(0xB9CFE4));
        g_fill(hdc, cr_of(mix_rgb(base, 0xFFFFFFu, 30)),
               (car->dir == 3) ? (x + pad + GS(2)) : (x + pad + ww + GS(3)),
               y + h / 2 - GS(2), w - pad * 2 - ww - GS(6), GS(4));
    } else {
        hh = GS(14);
        ww = w - pad * 4;
        wx = x + pad * 2;
        wy = (car->dir == 1) ? (y + h - pad - hh) : (y + pad);
        g_rr(hdc, wx, wy, ww, hh, GS(4), cr_of(0xDCEAF6), cr_of(0xB9CFE4));
        g_fill(hdc, cr_of(mix_rgb(base, 0xFFFFFFu, 30)),
               x + w / 2 - GS(2),
               (car->dir == 1) ? (y + pad + GS(2)) : (y + pad + hh + GS(3)),
               GS(4), h - pad * 2 - hh - GS(6));
    }

    /* 车头朝向; 如果这一侧正好通到门就把挡风玻璃刷绿, 门在车尾就刷一条绿灯带 */
    {
        int ax;
        int hd;
        int ex;

        ax = (car->dir >= 2) ? 1 : 0;
        hd = (car->dir == 1 || car->dir == 3) ? 1 : -1;
        ex = (g_ruCan[i] == 2) ? (int)g_ruCanD[i] : 0;
        if (ex == hd) {
            g_rr(hdc, wx, wy, ww, hh, GS(4), cr_of(0x3FA860), cr_of(0x2E7D32));
            ru_chev(hdc, wx + ww / 2, wy + hh / 2, ax, hd, 0xFFFFFFu, GS(5));
        } else {
            ru_chev(hdc, wx + ww / 2, wy + hh / 2, ax, hd, 0xB9CFE4u, GS(4));
            if (ex == -hd) {
                if (ax == 0) {
                    int ty;

                    ty = (hd > 0) ? (y + pad + GS(2)) : (y + h - pad - GS(5));
                    g_fill(hdc, cr_of(0x3FA860), x + pad + GS(2), ty,
                           w - pad * 2 - GS(4), GS(3));
                } else {
                    int tx;

                    tx = (hd > 0) ? (x + pad + GS(2)) : (x + w - pad - GS(5));
                    g_fill(hdc, cr_of(0x3FA860), tx, y + pad + GS(2),
                           GS(3), h - pad * 2 - GS(4));
                }
            }
        }
    }
}

/* 读 "12,-3;" 这种解法串里的一段整数 */
static int ru_atoi(const char **pp)
{
    const char *p;
    int sg;
    int v;

    p = *pp;
    sg = 1;
    v = 0;
    if (*p == '-') { sg = -1; p++; }
    while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; }
    if (*p == ',' || *p == ';') p++;
    *pp = p;
    return v * sg;
}

static void rush_paint(HDC hdc)
{
    HRGN clip;
    int bx;
    int by;
    int cs;
    int wall;
    int i;
    int k;
    int side;
    int idx;

    bx = g_bx;
    by = g_by;
    cs = g_cell;
    wall = GS(7);
    if (cs <= 0) return;

    /* 外圈: 深灰围墙 + 一圈白色虚线 */
    g_rr(hdc, bx - wall, by - wall, RUSH_N * cs + wall * 2, RUSH_N * cs + wall * 2,
         GS(7), cr_of(0x4B4E55), cr_of(0x3A3D43));
    /* 场地: 沙色水泥地 */
    g_fill(hdc, cr_of(0xE8DCC2), bx, by, RUSH_N * cs, RUSH_N * cs);
    /* 车位分隔: 细点线. 一帧几百个小段, 刷子只能建一次 */
    {
        HBRUSH bDot;
        HGDIOBJ obDot;
        RECT rr;

        bDot = CreateSolidBrush(cr_of(0xD5C6A6));
        obDot = SelectObject(hdc, bDot);
        for (i = 1; i < RUSH_N; i++) {
            for (k = GS(3); k < RUSH_N * cs - GS(3); k += GS(9)) {
                SetRect(&rr, bx + k, by + i * cs, bx + k + GS(4), by + i * cs + 1);
                FillRect(hdc, &rr, bDot);
                SetRect(&rr, bx + i * cs, by + k, bx + i * cs + 1, by + k + GS(4));
                FillRect(hdc, &rr, bDot);
            }
        }
        SelectObject(hdc, obDot);
        DeleteObject(bDot);
    }
    /* 围墙上的白虚线 */
    {
        HBRUSH bW;
        HGDIOBJ obW;
        RECT rr;

        bW = CreateSolidBrush(cr_of(0xE4E4E6));
        obW = SelectObject(hdc, bW);
        for (k = GS(2); k < RUSH_N * cs - GS(2); k += GS(11)) {
            SetRect(&rr, bx + k, by - wall, bx + k + GS(5), by - wall + GS(2));
            FillRect(hdc, &rr, bW);
            SetRect(&rr, bx + k, by + RUSH_N * cs + wall - GS(2), bx + k + GS(5),
                    by + RUSH_N * cs + wall);
            FillRect(hdc, &rr, bW);
            SetRect(&rr, bx - wall, by + k, bx - wall + GS(2), by + k + GS(5));
            FillRect(hdc, &rr, bW);
            SetRect(&rr, bx + RUSH_N * cs + wall - GS(2), by + k, bx + RUSH_N * cs + wall,
                    by + k + GS(5));
            FillRect(hdc, &rr, bW);
        }
        SelectObject(hdc, obW);
        DeleteObject(bW);
    }

    /* 出口: 围墙整格挖开, 铺一段浅绿车道 + 白路缘 + 门外绿箭头 */
    for (side = 0; side < 4; side++)
        for (idx = 0; idx < RUSH_N; idx++) {
            int gx;
            int gy;
            int gw;
            int gh;
            int ax;
            int sg;

            if (!ru_gate(side, idx)) continue;
            if (side == 0)      { gx = bx + idx * cs; gy = by - wall; }
            else if (side == 1) { gx = bx + idx * cs; gy = by + RUSH_N * cs; }
            else if (side == 2) { gx = bx - wall;     gy = by + idx * cs; }
            else                { gx = bx + RUSH_N * cs; gy = by + idx * cs; }
            gw = (side < 2) ? cs : wall;
            gh = (side < 2) ? wall : cs;
            /* 挖开整格 */
            g_fill(hdc, g_c_back, gx, gy, gw, gh);
            /* 车道: 从格子内外各伸一点 */
            if (side == 0)      g_fill(hdc, cr_of(0xC3E5C8), gx + GS(2), gy - GS(2), cs - GS(4), wall + GS(4));
            else if (side == 1) g_fill(hdc, cr_of(0xC3E5C8), gx + GS(2), gy - GS(2), cs - GS(4), wall + GS(4));
            else if (side == 2) g_fill(hdc, cr_of(0xC3E5C8), gx - GS(2), gy + GS(2), wall + GS(4), cs - GS(4));
            else                g_fill(hdc, cr_of(0xC3E5C8), gx - GS(2), gy + GS(2), wall + GS(4), cs - GS(4));
            /* 白路缘: 车道两侧各一小段 */
            if (side < 2) {
                g_fill(hdc, cr_of(0xF2F4F2), gx, gy, GS(3), gh);
                g_fill(hdc, cr_of(0xF2F4F2), gx + gw - GS(3), gy, GS(3), gh);
            } else {
                g_fill(hdc, cr_of(0xF2F4F2), gx, gy, gw, GS(3));
                g_fill(hdc, cr_of(0xF2F4F2), gx, gy + gh - GS(3), gw, GS(3));
            }
            /* 门外绿箭头 */
            ax = (side < 2) ? 0 : 1;
            sg = (side == 0 || side == 2) ? -1 : 1;
            if (side == 0)      { gx = bx + idx * cs + cs / 2; gy = by - wall / 2; }
            else if (side == 1) { gx = bx + idx * cs + cs / 2; gy = by + RUSH_N * cs + wall / 2; }
            else if (side == 2) { gx = bx - wall / 2;         gy = by + idx * cs + cs / 2; }
            else                { gx = bx + RUSH_N * cs + wall / 2; gy = by + idx * cs + cs / 2; }
            ru_chev(hdc, gx, gy, ax, sg, 0x2E9E4Fu, GS(4));
        }

    /* 裁到场地 + 围墙外一小圈: 出场的车能明显从门口开出去 */
    clip = CreateRectRgn(bx - wall - GS(9), by - wall - GS(9),
                         bx + RUSH_N * cs + wall + GS(9), by + RUSH_N * cs + wall + GS(9));
    SelectClipRgn(hdc, clip);
    for (i = 0; i < g_ruN; i++) ru_draw_car(hdc, i, bx, by, cs);
    SelectClipRgn(hdc, NULL);
    DeleteObject(clip);
}
/* ==================== 数独: 9×9, 每次现生成唯一解 ==================== */
#define SD_LV_COUNT 12
#define SD_N 9

static unsigned char g_sdS[81];   /* 完整解 */
static unsigned char g_sdG[81];   /* 当前盘面 */
static unsigned char g_sdFix[81]; /* 1 = 题目给的, 改不了 */
static int g_sdSel = 0;
static int g_sdLv = 0;
static int g_sdHelp = 0;
static int g_sdHelpSeen = 0;
static int g_sdNodes = 0;

static int sd_ok(unsigned char *g, int p, int v)
{
    int r;
    int c;
    int i;
    int br;
    int bc;

    r = p / 9;
    c = p % 9;
    br = (r / 3) * 3;
    bc = (c / 3) * 3;
    for (i = 0; i < 9; i++) {
        if (g[r * 9 + i] == v) return 0;
        if (g[i * 9 + c] == v) return 0;
        if (g[(br + i / 3) * 9 + bc + i % 3] == v) return 0;
    }
    return 1;
}

/* 数解, 到 lim 个就停; 返回 1 表示"够了, 别再往下搜" */
static int sd_count(unsigned char *g, int *cnt, int lim)
{
    int p;
    int v;

    p = 0;
    while (p < 81 && g[p]) p++;
    if (p == 81) { (*cnt)++; return *cnt >= lim; }
    if (++g_sdNodes > 60000) { *cnt = 2; return 1; }
    for (v = 1; v <= 9; v++) {
        if (!sd_ok(g, p, v)) continue;
        g[p] = (unsigned char)v;
        if (sd_count(g, cnt, lim)) { g[p] = 0; return 1; }
        g[p] = 0;
    }
    return 0;
}

static void sd_shuf(int *a, int n)
{
    int i;
    int j;
    int t;

    for (i = n - 1; i > 0; i--) {
        j = rand() % (i + 1);
        t = a[i]; a[i] = a[j]; a[j] = t;
    }
}

static void sd_new(int lv)
{
    int givens;
    int i;
    int k;
    int order[81];
    int dmap[9], rmap[9], cmap[9];
    int band[3], row[3], stk[3], col[3];
    int blanks;
    int target;

    if (lv < 0) lv = 0;
    if (lv >= SD_LV_COUNT) lv = SD_LV_COUNT - 1;
    g_sdLv = lv;
    g_gWin = 0;
    g_gMoves = 0;
    g_gScore = 0;
    g_sdSel = 0;
    if (!g_sdHelpSeen) g_sdHelp = 1;      /* 头一次打开先把规则摊开 */

    for (i = 0; i < 9; i++) { dmap[i] = i; rmap[i] = i; cmap[i] = i; }
    sd_shuf(dmap, 9);
    for (i = 0; i < 3; i++) { band[i] = i; stk[i] = i; }
    sd_shuf(band, 3);
    sd_shuf(stk, 3);
    for (i = 0; i < 3; i++) {
        for (k = 0; k < 3; k++) { row[k] = k; col[k] = k; }
        sd_shuf(row, 3);
        sd_shuf(col, 3);
        for (k = 0; k < 3; k++) {
            rmap[i * 3 + k] = band[i] * 3 + row[k];
            cmap[i * 3 + k] = stk[i] * 3 + col[k];
        }
    }
    for (i = 0; i < 9; i++) {
        for (k = 0; k < 9; k++) {
            int rr = rmap[i];
            int cc = cmap[k];
            g_sdS[i * 9 + k] = (unsigned char)(dmap[(rr * 3 + rr / 3 + cc) % 9] + 1);
        }
    }
    givens = lv < 4 ? 44 : (lv < 8 ? 34 : 27);
    for (i = 0; i < 81; i++) { g_sdG[i] = g_sdS[i]; g_sdFix[i] = 1; }
    for (i = 0; i < 81; i++) order[i] = i;
    sd_shuf(order, 81);
    blanks = 0;
    target = 81 - givens;
    for (i = 0; i < 81 && blanks < target; i++) {
        int p = order[i];
        int v = g_sdG[p];
        int cnt = 0;
        g_sdG[p] = 0;
        g_sdNodes = 0;
        sd_count(g_sdG, &cnt, 2);         /* 只有一个解才敢挖 */
        if (cnt == 1) {
            blanks++;
            g_sdFix[p] = 0;
        } else {
            g_sdG[p] = (unsigned char)v;
        }
    }
}

static int sd_dup(int p)
{
    int v;
    int r;
    int c;
    int i;
    int br;
    int bc;

    v = g_sdG[p];
    if (!v) return 0;
    r = p / 9;
    c = p % 9;
    br = (r / 3) * 3;
    bc = (c / 3) * 3;
    for (i = 0; i < 9; i++) {
        if (r * 9 + i != p && g_sdG[r * 9 + i] == v) return 1;
        if (i * 9 + c != p && g_sdG[i * 9 + c] == v) return 1;
        if ((br + i / 3) * 9 + (bc + i % 3) != p &&
            g_sdG[(br + i / 3) * 9 + (bc + i % 3)] == v) return 1;
    }
    return 0;
}

static void sd_check(void)
{
    int i;
    for (i = 0; i < 81; i++) {
        if (!g_sdG[i]) return;
        if (sd_dup(i)) return;
    }
    g_gWin = 1;
    g_sdHelp = 0;
}

static void sd_input(int v)
{
    if (g_gWin) return;
    if (g_sdSel < 0 || g_sdSel > 80) return;
    if (g_sdFix[g_sdSel]) return;
    if (g_sdG[g_sdSel] == v) return;
    g_sdG[g_sdSel] = (unsigned char)v;
    if (v) g_gMoves++;
    sd_check();
}

static void sd_click(int r, int c)
{
    g_sdSel = r * 9 + c;
}

static void sd_paint(HDC hdc)
{
    int i;
    int k;
    int bx;
    int by;
    int cs;
    int selv;

    bx = g_bx;
    by = g_by;
    cs = g_cell;
    g_rr(hdc, bx - GS(5), by - GS(5), SD_N * cs + GS(10), SD_N * cs + GS(10),
         GS(6), cr_of(0xFFFFFF), g_c_line);
    selv = (g_sdSel >= 0 && g_sdSel < 81) ? g_sdG[g_sdSel] : 0;
    for (i = 0; i < SD_N; i++) {
        for (k = 0; k < SD_N; k++) {
            int p = i * 9 + k;
            int x = bx + k * cs;
            int y = by + i * cs;
            COLORREF bg = cr_of(0xFFFFFF);
            if (g_sdFix[p]) bg = cr_of(0xF1F4F8);
            if (selv && g_sdG[p] == selv && !g_sdFix[p] && g_sdSel != p) bg = cr_of(0xDEEAF8);
            if (g_sdSel == p) bg = cr_of(0xC7DBF2);
            g_fill(hdc, bg, x + 1, y + 1, cs - 1, cs - 1);
        }
    }
    for (i = 0; i <= SD_N; i++) {
        int w = (i % 3 == 0) ? GS(2) : 1;
        COLORREF c = (i % 3 == 0) ? cr_of(0x44505C) : cr_of(0xC3CDD8);
        g_fill(hdc, c, bx + i * cs - w / 2, by, w, SD_N * cs);
        g_fill(hdc, c, bx, by + i * cs - w / 2, SD_N * cs, w);
    }
    for (i = 0; i < 81; i++) {
        char t[2];
        int x;
        int y;
        COLORREF col;

        if (!g_sdG[i]) continue;
        t[0] = (char)('0' + g_sdG[i]);
        t[1] = 0;
        x = bx + (i % 9) * cs;
        y = by + (i / 9) * cs;
        if (sd_dup(i)) col = cr_of(0xD9433F);
        else if (g_sdFix[i]) col = cr_of(0x2B3540);
        else col = cr_of(0x1F6FD0);
        g_txt(hdc, t, x, y, cs, cs, g_gFontBig, col,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

/* 规则说明: 盖在棋盘上, 点 ? 或任意处收起 */
static void sd_help_paint(HDC hdc)
{
    int x;
    int y;
    int w;
    int h;

    x = g_bx - GS(10);
    y = g_by - GS(10);
    w = SD_N * g_cell + GS(20);
    h = SD_N * g_cell + GS(20);
    g_rr(hdc, x, y, w, h, GS(8), cr_of(0xFBFCFD), cr_of(0x8FA0B2));
    g_txt(hdc, S_SD_HELP_TITLE, x + GS(14), y + GS(10), w - GS(28), GS(26),
          g_gFontBig, cr_of(0x2B3540), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    g_txt(hdc, S_SD_HELP_T1, x + GS(14), y + GS(46), w - GS(28), GS(20), g_gFont,
          g_c_text, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    g_txt(hdc, S_SD_HELP_T2, x + GS(14), y + GS(70), w - GS(28), GS(20), g_gFont,
          g_c_text, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    g_txt(hdc, S_SD_HELP_T3, x + GS(14), y + GS(102), w - GS(28), GS(20), g_gFont,
          g_c_text, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    g_txt(hdc, S_SD_HELP_T4, x + GS(14), y + GS(126), w - GS(28), GS(20), g_gFont,
          g_c_text, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    g_txt(hdc, S_SD_HELP_T5, x + GS(14), y + GS(158), w - GS(28), GS(20), g_gFont,
          cr_of(0xD9433F), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    g_txt(hdc, S_SD_HELP_T6, x + GS(14), y + h - GS(28), w - GS(28), GS(20), g_gFont,
          g_c_sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

static const char *game_title(void)
{
    if (g_gameKind == GAME_2048) return S_GAME_2048;
    if (g_gameKind == GAME_PUZ) return S_GAME_PUZ;
    if (g_gameKind == GAME_SOKO) return S_GAME_SOKO;
    if (g_gameKind == GAME_PIPE) return S_GAME_PIPE;
    if (g_gameKind == GAME_MEMO) return S_GAME_MEMO;
    if (g_gameKind == GAME_MINE) return S_GAME_MINE;
    if (g_gameKind == GAME_MATCH) {
        static char tbuf[24];
        if (g_mtLv >= MT_INF) sprintf(tbuf, "%s %s", S_GAME_MATCH, S_GAME_INF);
        else sprintf(tbuf, "%s %d/%d", S_GAME_MATCH, g_mtLv + 1, MT_LV_COUNT);
        return tbuf;
    }
    if (g_gameKind == GAME_LINK) {
        static char tbuf2[24];
        sprintf(tbuf2, "%s %d/%d", S_GAME_LINK, g_lkLv + 1, LK_LV_COUNT);
        return tbuf2;
    }
    if (g_gameKind == GAME_TETRIS) return S_GAME_TETRIS;
    if (g_gameKind == GAME_RUSH) {
        static char tbuf3[24];
        sprintf(tbuf3, "%s %d/%d", S_GAME_RUSH, g_ruLv + 1, RUSH_LV_COUNT);
        return tbuf3;
    }
    if (g_gameKind == GAME_SUDOKU) {
        static char tbuf4[24];
        sprintf(tbuf4, "%s %d/%d", S_GAME_SUDOKU, g_sdLv + 1, SD_LV_COUNT);
        return tbuf4;
    }
    return "";
}

/* 双缓冲: 整帧先画进内存位图, 最后一次 BitBlt 贴到窗口.
   原来是逐笔直接画窗口 DC —— 扫雷 480 个格子要几十毫秒, 画到一半就被看见, 也就是"闪" */
static HDC g_gBufDc = NULL;
static HBITMAP g_gBufBmp = NULL;
static HGDIOBJ g_gBufOld = NULL;
static int g_gBufW = 0;
static int g_gBufH = 0;

static void game_buf_free(void)
{
    if (!g_gBufDc) return;
    SelectObject(g_gBufDc, g_gBufOld);
    DeleteObject(g_gBufBmp);
    DeleteDC(g_gBufDc);
    g_gBufDc = NULL;
    g_gBufBmp = NULL;
    g_gBufOld = NULL;
    g_gBufW = 0;
    g_gBufH = 0;
}

static HDC game_buf_get(HDC hdc, int w, int h)
{
    if (g_gBufDc && g_gBufW == w && g_gBufH == h) return g_gBufDc;
    game_buf_free();
    g_gBufDc = CreateCompatibleDC(hdc);
    if (!g_gBufDc) return NULL;
    g_gBufBmp = CreateCompatibleBitmap(hdc, w, h);
    if (!g_gBufBmp) {
        DeleteDC(g_gBufDc);
        g_gBufDc = NULL;
        return NULL;
    }
    g_gBufOld = SelectObject(g_gBufDc, g_gBufBmp);
    g_gBufW = w;
    g_gBufH = h;
    return g_gBufDc;
}

/* ---- 性能取证 (--gperf) ----
   把"开窗 -> 建字体 -> 预热 -> 显示 -> 首帧"各阶段耗时、每帧绘制耗时、定时器实际间隔
   落进 gperf.txt. 不带 --gperf 时只多一次 if 判断, 零开销. 5 秒后自动关窗 */
static int g_perfMode = 0;
#define PERF_N 400
static LONGLONG g_qpcFreq = 0;
static int g_paintUs[PERF_N];
static int g_paintAt[PERF_N];
static int g_paintN = 0;
static int g_timerGap[PERF_N];
static int g_timerN = 0;
static int g_timerMax = 0;
static int g_timerLate = 0;
static DWORD g_perfT0 = 0;
static DWORD g_perfTick[8];
static int g_timerPeriod = 0;
static int g_msWin = 0;
static int g_msFont = 0;
static int g_msWarm1 = 0;
static int g_msWarm2 = 0;
static int g_msShow = 0;
static int g_usFirst = 0;
static int g_accBg = 0;
static int g_accHdr = 0;
static int g_accBoard = 0;
static int g_accFoot = 0;
static int g_drawN = 0;
static int g_animGap[PERF_N];
static int g_animN = 0;
static int g_animMax = 0;

static LONGLONG qpc_now(void)
{
    LARGE_INTEGER t;
    if (!g_qpcFreq) {
        QueryPerformanceFrequency(&t);
        g_qpcFreq = t.QuadPart;
    }
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

static int qpc_us(LONGLONG a, LONGLONG b)
{
    if (!g_qpcFreq) return 0;
    return (int)((b - a) * 1000000 / g_qpcFreq);
}

static int g_perfTickId = 0;
static HWND g_perfWnd = NULL;

static void CALLBACK perf_anim_cb(UINT id, UINT msg, DWORD_PTR user, DWORD_PTR p1, DWORD_PTR p2)
{
    if (g_perfWnd) PostMessage(g_perfWnd, WM_APP + 7, 0, 0);   /* 定时器线程: 只投递, 不碰界面 */
}

static void perf_paint_done(LONGLONG t0)
{
    int us;

    if (!g_perfMode) return;
    us = qpc_us(t0, qpc_now());
    if (g_paintN < PERF_N) {
        g_paintUs[g_paintN] = us;
        g_paintAt[g_paintN] = (int)(GetTickCount() - g_perfT0);
        g_paintN++;
    }
    if (!g_usFirst) g_usFirst = us;
}

static void perf_dump(void)
{
    FILE *f;
    int i;
    int mn;
    int mx;
    LONGLONG sum;

    if (!g_perfMode || !g_paintN) return;
    f = fopen("gperf.txt", "w");
    if (!f) return;
    fprintf(f, "stage win=%dms font=%dms warm1=%dms warm2=%dms show=%dms first_us=%d timer_period=%dms\n",
            g_msWin, g_msFont, g_msWarm1, g_msWarm2, g_msShow, g_usFirst, g_timerPeriod);
    mn = g_paintUs[0];
    mx = g_paintUs[0];
    sum = 0;
    for (i = 0; i < g_paintN; i++) {
        if (g_paintUs[i] < mn) mn = g_paintUs[i];
        if (g_paintUs[i] > mx) mx = g_paintUs[i];
        sum += g_paintUs[i];
    }
    fprintf(f, "paint n=%d min=%dus avg=%dus max=%dus\n", g_paintN, mn, (int)(sum / g_paintN), mx);
    if (g_drawN)
        fprintf(f, "phase bg=%dus hdr=%dus board=%dus foot=%dus (avg of %d)\n",
                g_accBg / g_drawN, g_accHdr / g_drawN, g_accBoard / g_drawN,
                g_accFoot / g_drawN, g_drawN);
    for (i = 0; i < g_paintN && i < 30; i++)
        fprintf(f, "p%d at=%dms us=%d\n", i, g_paintAt[i], g_paintUs[i]);
    fprintf(f, "timer n=%d maxgap=%dms late=%d\n", g_timerN, g_timerMax, g_timerLate);
    if (g_animN) {
        fprintf(f, "anim n=%d max=%dms:", g_animN, g_animMax);
        for (i = 0; i < g_animN && i < 40; i++) fprintf(f, " %d", g_animGap[i]);
        fprintf(f, "\n");
    }
    for (i = 0; i < g_timerN && i < 50; i++)
        fprintf(f, "t%d gap=%dms\n", i, g_timerGap[i]);
    fclose(f);
}

static void game_draw_footer(HDC hdc, int w, int h, COLORREF cbtn_fill, COLORREF cbtn_hot,
                              COLORREF cbtn_edge)
{
    char buf[96];
    int statusY;
    int i;

    statusY = game_status_y();
    g_fill(hdc, g_c_back, 0, statusY - GS(16), w, h - (statusY - GS(16)));
    /* 状态行 */
    if (g_gWin) {
        int more;
        more = 0;
        if (game_can_next()) more = 1;
        g_txt(hdc, more ? S_GAME_NEXT : S_GAME_WIN, g_bx, statusY, GS(250), GS(24),
              g_gFont, g_c_text, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    } else {
        int dead;
        dead = 0;
        if (g_gameKind == GAME_MATCH) {
            int sx;
            if (g_mtMaxMoves > 0)
                sprintf(buf, "%s %d/%d", S_GAME_MOVES, g_gMoves, g_mtMaxMoves);
            else
                sprintf(buf, "%s %d", S_GAME_MOVES, g_gMoves);
            g_txt(hdc, buf, g_bx, statusY, GS(100), GS(24), g_gFont, g_c_text,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            sx = GS(196);
            if (g_mtTarget > 0) {
                HBRUSH brT;
                HGDIOBJ obT;
                int cr;
                cr = GS(13);
                brT = CreateSolidBrush(cr_of(MT_C[g_mtTarget - 1]));
                obT = SelectObject(hdc, brT);
                SelectObject(hdc, GetStockObject(NULL_PEN));
                Ellipse(hdc, g_bx + GS(104), statusY + GS(5),
                        g_bx + GS(104) + cr, statusY + GS(5) + cr);
                SelectObject(hdc, obT);
                DeleteObject(brT);
                sprintf(buf, "%d/%d", g_mtGot[g_mtTarget - 1], g_mtNeed);
                g_txt(hdc, buf, g_bx + GS(122), statusY, GS(76), GS(24), g_gFont, g_c_text,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            } else {
                sx = GS(104);           /* 无限模式: 分数挪到左边, 空出的位置什么也不画 */
            }
            sprintf(buf, "%s %d", S_GAME_SCORE, g_gScore);
            g_txt(hdc, buf, g_bx + sx, statusY, GS(130), GS(24), g_gFont, g_c_sub,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            if (g_mtOver) {
                g_txt(hdc, S_GAME_NOLEFT, g_bx, statusY + GS(22), GS(240), GS(20),
                      g_gFont, g_c_sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }
        } else {
            sprintf(buf, "%s %d", S_GAME_MOVES, g_gMoves);
            g_txt(hdc, buf, g_bx, statusY, GS(110), GS(24), g_gFont, g_c_text,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            if (g_gameKind == GAME_SOKO || g_gameKind == GAME_PIPE ||
                g_gameKind == GAME_RUSH) {
                sprintf(buf, "%s %d/%d", S_GAME_LV, game_cur_lv() + 1, game_lv_count());
                g_txt(hdc, buf, g_bx + GS(112), statusY, GS(110), GS(24), g_gFont, g_c_sub,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }
            if (g_gameKind == GAME_RUSH) {
                sprintf(buf, "%s %d/%d", S_GAME_LEFT, g_ruOut, g_ruN);
                g_txt(hdc, buf, g_bx + GS(202), statusY, GS(110), GS(24), g_gFont, g_c_sub,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }
            if (g_gameKind == GAME_TETRIS) {
                sprintf(buf, "%s %d", S_GAME_SCORE, g_gScore);
                g_txt(hdc, buf, g_bx + GS(96), statusY, GS(96), GS(24), g_gFont, g_c_text,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                sprintf(buf, "%s %d  %s %d", S_GAME_LINES, g_tetLines, S_GAME_LVL, g_tetLv);
                g_txt(hdc, buf, g_bx + GS(196), statusY, GS(160), GS(24), g_gFont, g_c_sub,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                if (g_tetOver) dead = 1;
            }
            if (g_gameKind == GAME_LINK) {
                sprintf(buf, "%s %d/%d", S_GAME_LEFT, g_lkLeft, LK_R * LK_C / 2);
                g_txt(hdc, buf, g_bx + GS(96), statusY, GS(110), GS(24), g_gFont, g_c_text,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                sprintf(buf, "%s %d", S_GAME_SCORE, g_gScore);
                g_txt(hdc, buf, g_bx + GS(212), statusY, GS(140), GS(24),
                      g_gFont, g_c_sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }
            if (g_gameKind == GAME_2048) {
                sprintf(buf, "%s %d", S_GAME_SCORE, g_gScore);
                g_txt(hdc, buf, g_bx + GS(112), statusY, GS(120), GS(24), g_gFont, g_c_sub,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                dead = !g2048_can_move();
            }
            if (g_gameKind == GAME_MINE && !g_gWin) {
                sprintf(buf, "%s %d", S_GAME_MINES, g_mineN - mine_flag_count());
                g_txt(hdc, buf, g_bx + GS(112), statusY, GS(120), GS(24), g_gFont, g_c_sub,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }
            if (g_gameKind == GAME_MINE && g_mineOver) {
                dead = 0;
                g_txt(hdc, S_GAME_LOSE, g_bx + GS(112), statusY, GS(160), GS(24), g_gFont,
                      g_c_sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            } else if (dead) {
                g_txt(hdc, S_GAME_OVER, g_bx, statusY - GS(20), GS(240), GS(20), g_gFont,
                      g_c_sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }
        }
    }

    /* 方向键 */
    if (g_gameKind == GAME_2048) {
        for (i = 0; i < 4; i++) {
            POINT p[3];
            int cx;
            int cy;
            int r;
            g_rr(hdc, g_gArrow[i].x, g_gArrow[i].y, g_gArrow[i].w, g_gArrow[i].h, GS(6),
                 cbtn_fill, cbtn_edge);
            cx = g_gArrow[i].x + g_gArrow[i].w / 2;
            cy = g_gArrow[i].y + g_gArrow[i].h / 2;
            r = g_gArrow[i].h / 2 - GS(7);
            if (r < 2) r = 2;
            if (i == 0)      { p[0].x = cx - r; p[0].y = cy; p[1].x = cx + r; p[1].y = cy - r; p[2].x = cx + r; p[2].y = cy + r; }
            else if (i == 1) { p[0].x = cx; p[0].y = cy - r; p[1].x = cx - r; p[1].y = cy + r; p[2].x = cx + r; p[2].y = cy + r; }
            else if (i == 2) { p[0].x = cx; p[0].y = cy + r; p[1].x = cx - r; p[1].y = cy - r; p[2].x = cx + r; p[2].y = cy - r; }
            else             { p[0].x = cx + r; p[0].y = cy; p[1].x = cx - r; p[1].y = cy - r; p[2].x = cx - r; p[2].y = cy + r; }
            {
                HBRUSH br2;
                HGDIOBJ ob2;
                br2 = CreateSolidBrush(g_c_text);
                ob2 = SelectObject(hdc, br2);
                Polygon(hdc, p, 3);
                SelectObject(hdc, ob2);
                DeleteObject(br2);
            }
        }
    }

    panel_draw_btn(hdc, &g_gRestart, S_GAME_RESTART, GS(8),
                   g_gHotId == 3 ? cbtn_hot : cbtn_fill, cbtn_edge, g_c_text, g_gFont);
    if (g_gNext.w > 0) {
        /* 通关后点亮, 一眼看见该点哪儿 */
        panel_draw_btn(hdc, &g_gNext, S_GAME_NEXT_BTN, GS(8),
                       g_gWin ? cr_of(mix_rgb(SKINS[g_skin].eye, SKINS[g_skin].body, 70))
                              : (g_gHotId == 4 ? cbtn_hot : cbtn_fill),
                       cbtn_edge, g_gWin ? cr_of(SKINS[g_skin].visor) : g_c_text, g_gFont);
    }
    if (g_gUndo.w > 0) {
        panel_draw_btn(hdc, &g_gUndo, S_GAME_UNDO, GS(8),
                       g_gHotId == 6 ? cbtn_hot : cbtn_fill, cbtn_edge,
                       g_undoOk ? g_c_text : cbtn_edge, g_gFont);
    }
    panel_draw_btn(hdc, &g_gSwap, S_GAME_SWAP, GS(8),
                   g_gHotId == 5 ? cbtn_hot : cbtn_fill, cbtn_edge, g_c_text, g_gFont);

}

/* ==================== 成绩: 最高分 / 最少步数 / 最快通关 ==================== */
static int g_recDone = 0;       /* 本局已经记过 */
static int g_newRec = 0;        /* 本次破的项: 1 分 2 步 4 时 */
static int g_recDirty = 0;      /* 分数改过但还没落盘 */
static DWORD g_gT0 = 0;         /* 本局开始时刻 */

static void rec_begin(void)
{
    g_recDone = 0;
    g_newRec = 0;
    g_gT0 = GetTickCount();
}

static int rec_secs(void)
{
    if (!g_gT0) return 0;
    return (int)((GetTickCount() - g_gT0) / 1000);
}

/* 破了就更新内存并落盘; 返回本次破了哪几项 (bit 1/2/4) */
static int rec_maybe(int kind, int hasScore, int score, int hasMoves, int moves,
                     int hasTime, int secs)
{
    int ch;

    ch = 0;
    if (kind < 1 || kind > GAME_REC_N) return 0;
    if (hasScore && score > g_recScore[kind]) { g_recScore[kind] = score; ch |= 1; }
    if (hasMoves && moves > 0 && (!g_recMoves[kind] || moves < g_recMoves[kind])) {
        g_recMoves[kind] = moves;
        ch |= 2;
    }
    if (hasTime && secs > 0 && (!g_recTime[kind] || secs < g_recTime[kind])) {
        g_recTime[kind] = secs;
        ch |= 4;
    }
    if (ch) {
        g_newRec |= ch;
        config_save();
    }
    return ch;
}

/* 一局结束(赢/输/无路可走)时结一次账; 由 game_draw 每帧调用, 靠 g_recDone 只记一次 */
/* 分数一破就往内存里记(每帧都可能变), 但只在关窗/退出时落盘, 免得刷分时反复写文件 */
static void rec_flush(void)
{
    if (!g_recDirty) return;
    g_recDirty = 0;
    config_save();
}

static void rec_check(void)
{
    int k;
    int over;
    int win;

    if (g_diagMode) return;
    k = g_gameKind;
    if (k < 1 || k > GAME_REC_N) return;
    if (g_gScore > g_recScore[k]) {     /* 无限三消/2048 中途也算数 */
        g_recScore[k] = g_gScore;
        g_newRec |= 1;
        g_recDirty = 1;
    }
    if (g_recDone) return;
    over = 0;
    win = 0;
    if (k == GAME_TETRIS) over = g_tetOver;
    else if (k == GAME_MINE) { over = (g_mineOver || g_gWin); win = g_gWin; }
    else if (k == GAME_MATCH) over = (g_mtOver || g_gWin) ? 1 : 0, win = g_gWin;
    else if (k == GAME_2048) { over = (g_gWin || !g2048_can_move()) ? 1 : 0; win = g_gWin; }
    else { over = g_gWin; win = g_gWin; }
    if (!over) return;
    g_recDone = 1;
    /* 步数/时间: 只在真通关时记, 否则"最少步数"会被输掉的局刷小 */
    rec_maybe(k, 0, 0, (win && k != GAME_SUDOKU) ? 1 : 0, g_gMoves, win, rec_secs());
}

static void rec_mmss(int secs, char *out)
{
    sprintf(out, "%d:%02d", secs / 60, secs % 60);
}

/* 靠在棋盘右上方那一小条: "最高 1234 · 最少 128 步 · 最快 1:23" */
static void rec_draw(HDC hdc)
{
    char buf[96];
    char t[16];
    int k;
    int n;

    k = g_gameKind;
    if (k < 1 || k > GAME_REC_N) return;
    buf[0] = 0;
    n = 0;
    if (g_recScore[k] > 0) {
        sprintf(buf + strlen(buf), "%s%s %d", n++ ? "  " : "", S_REC_BEST, g_recScore[k]);
    }
    if (g_recMoves[k] > 0) {
        sprintf(buf + strlen(buf), "%s%s %d %s", n++ ? "  " : "", S_REC_FEW,
                g_recMoves[k], S_REC_STEPS);
    }
    if (g_recTime[k] > 0) {
        rec_mmss(g_recTime[k], t);
        sprintf(buf + strlen(buf), "%s%s %s", n++ ? "  " : "", S_REC_FAST, t);
    }
    if (!n) {
        g_txt(hdc, S_REC_NONE, g_bx, GS(55), g_gBW, GS(17), g_gFont, g_c_sub,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        return;
    }
    if (g_newRec)
        sprintf(buf + strlen(buf), "  %s", S_REC_NEW);
    g_txt(hdc, buf, g_bx - GS(40), GS(55), g_gBW + GS(40), GS(17), g_gFont,
          g_newRec ? cr_of(0xFFE0712Bu) : g_c_sub,
          DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
}

static void game_draw(HDC hdc, int w, int h)
{
    char buf[96];
    COLORREF cbtn_fill;
    COLORREF cbtn_edge;
    COLORREF cbtn_hot;
    int statusY;
    int i;

    LONGLONG pa;
    LONGLONG pb;
    LONGLONG pc;

    rec_check();
    game_colors();
    pa = g_perfMode ? qpc_now() : 0;
    g_fill(hdc, g_c_back, 0, 0, w, h);
    pb = g_perfMode ? qpc_now() : 0;

    g_txt(hdc, game_title(), GS(20), GS(8), GS(240), GS(34), g_gFontBig, g_c_text,
          DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    g_txt(hdc, g_gHint, GS(20), GS(40), GS(g_gVW - 180), GS(20), g_gFont, g_c_sub,
          DT_LEFT | DT_VCENTER | DT_SINGLELINE);      /* 宽度按窗口算, 右边给角色留位 */
    if (g_gameKind != GAME_SUDOKU)
        game_mascot(hdc, g_gPin.x - GS(60), GS(8), GS(54), GS(34));
    rec_draw(hdc);
    pc = g_perfMode ? qpc_now() : 0;

    cbtn_fill = cr_of(mix_rgb(SKINS[g_skin].body, 0xFFFFFFFFu, 90));
    cbtn_edge = g_c_line;
    cbtn_hot = cr_of(mix_rgb(SKINS[g_skin].body, 0xFFFFFFFFu, 72));
    panel_draw_btn(hdc, &g_gClose, S_GAME_CLOSE, GS(8),
                   g_gHotId == 1 ? cbtn_hot : cbtn_fill, cbtn_edge, g_c_text, g_gFont);
    panel_draw_btn(hdc, &g_gPin, S_GAME_PIN, GS(8),
                   g_gTopMost ? cr_of(mix_rgb(SKINS[g_skin].eye, SKINS[g_skin].body, 70))
                              : (g_gHotId == 2 ? cbtn_hot : cbtn_fill),
                   cbtn_edge, g_gTopMost ? cr_of(SKINS[g_skin].visor) : g_c_text, g_gFont);

    if (g_gHelp.w > 0) {
        g_rr(hdc, g_gHelp.x, g_gHelp.y, g_gHelp.w, g_gHelp.h, GS(9),
             g_sdHelp ? cr_of(0xC7DBF2) : (g_gHotId == 7 ? cbtn_hot : cbtn_fill), g_c_line);
        g_txt(hdc, "?", g_gHelp.x, g_gHelp.y, g_gHelp.w, g_gHelp.h, g_gFontBig, g_c_text,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    if (g_gameKind == GAME_2048) g2048_paint(hdc);
    else if (g_gameKind == GAME_PUZ) puz_paint(hdc);
    else if (g_gameKind == GAME_SOKO) soko_paint(hdc);
    else if (g_gameKind == GAME_PIPE) pipe_paint(hdc);
    else if (g_gameKind == GAME_MEMO) memo_paint(hdc);
    else if (g_gameKind == GAME_MINE) mine_paint(hdc);
    else if (g_gameKind == GAME_MATCH) mt_paint(hdc);
    else if (g_gameKind == GAME_TETRIS) tet_paint(hdc);
    else if (g_gameKind == GAME_LINK) lk_paint(hdc);
    else if (g_gameKind == GAME_RUSH) rush_paint(hdc);
    else if (g_gameKind == GAME_SUDOKU) sd_paint(hdc);

    if (g_perfMode) {
        LONGLONG pd;
        pd = qpc_now();
        g_accBg += qpc_us(pa, pb);
        g_accHdr += qpc_us(pb, pc);
        g_accBoard += qpc_us(pc, pd);
        g_drawN++;
    }
    game_draw_footer(hdc, w, h, cbtn_fill, cbtn_hot, cbtn_edge);
    if (g_gameKind == GAME_SUDOKU && g_sdHelp) sd_help_paint(hdc);
    if (g_perfMode && g_drawN) g_accFoot += qpc_us(pc, qpc_now());
}

static void game_paint(HWND hwnd, HDC hdc)
{
    RECT rc;
    int w;
    int h;
    HDC mdc;
    LONGLONG t0;

    GetClientRect(hwnd, &rc);
    w = rc.right;
    h = rc.bottom;
    if (w <= 0 || h <= 0) return;
    t0 = g_perfMode ? qpc_now() : 0;
    mdc = game_buf_get(hdc, w, h);
    if (!mdc) {                       /* 建不出缓冲就直接画, 别白屏 */
        game_draw(hdc, w, h);
        perf_paint_done(t0);
        return;
    }
    game_draw(mdc, w, h);
    BitBlt(hdc, 0, 0, w, h, mdc, 0, 0, SRCCOPY);
    perf_paint_done(t0);
}

static void game_region(HWND h, int w, int hh)
{
    HRGN rgn;
    char buf[8];

    /* 直角优先: Win10 没有原生圆角, 圆角只能靠窗口区域裁剪,
       DWM 每次合成都要按这个区域再处理一遍 —— 桌面小游戏不值得为 4 个角付这笔钱.
       想要圆角: set DESKPET_ROUND=1 */
    buf[0] = 0;
    if (GetEnvironmentVariableA("DESKPET_ROUND", buf, sizeof(buf)) <= 0 ||
        buf[0] == '0') {
        SetWindowRgn(h, 0, TRUE);     /* 空区域 = 还原成矩形 */
        return;
    }
    rgn = CreateRoundRectRgn(0, 0, w + 1, hh + 1, GS(14), GS(14));
    SetWindowRgn(h, rgn, TRUE);
}

static void game_setup(int kind);

static void game_click(HWND hwnd, int x, int y)
{
    int dx;
    int dy;
    int i;

    if (g_hit(&g_gClose, x, y)) {
        DestroyWindow(hwnd);
        return;
    }
    if (g_hit(&g_gPin, x, y)) {
        g_gTopMost = g_gTopMost ? 0 : 1;
        SetWindowPos(hwnd, g_gTopMost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }
    if (g_hit(&g_gRestart, x, y)) {
        if (game_has_lv()) game_go_lv(game_cur_lv());
        else game_setup(g_gameKind);
        game_layout();
        rec_begin();
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }
    if (g_gNext.w > 0 && g_hit(&g_gNext, x, y)) {
        game_go_lv(game_cur_lv() + 1);
        game_layout();
        rec_begin();
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }
    if (g_hit(&g_gSwap, x, y)) {
        game_open(g_gameKind + 1);
        return;
    }
    if (g_gHelp.w > 0 && g_hit(&g_gHelp, x, y)) {
        g_sdHelp = g_sdHelp ? 0 : 1;
        if (!g_sdHelp) g_sdHelpSeen = 1;
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }
    if (g_gUndo.w > 0 && g_hit(&g_gUndo, x, y)) {
        g2048_undo();
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    if (g_gameKind == GAME_2048) {
        for (i = 0; i < 4; i++)
            if (g_hit(&g_gArrow[i], x, y)) {
                g2048_move(i);
                InvalidateRect(hwnd, NULL, FALSE);
                return;
            }
    } else {
        int r;
        int c;
        if (g_board_cell(x, y, &r, &c)) {
            if (g_gameKind == GAME_PUZ) {
                puz_click(r, c);
            } else if (g_gameKind == GAME_SOKO) {
                if (abs(r - g_py) + abs(c - g_px) == 1) soko_move(r - g_py, c - g_px);
            } else if (g_gameKind == GAME_PIPE) {
                int k;
                k = r * g_bc + c;
                if (k == 0) return;            /* 水源格是水龙头, 不给转 */
                if (g_pipeAnimIdx >= 0) {      /* 上一格还没转完, 先让它落地 */
                    g_pipeRot[g_pipeAnimIdx] =
                        (unsigned char)((g_pipeRot[g_pipeAnimIdx] + 1) & 3);
                    g_pipeAnimIdx = -1;
                    pipe_flow();
                    if (g_pipeWet[g_br * g_bc - 1]) g_gWin = 1;
                }
                g_gMoves++;
                g_pipeAnimIdx = k;             /* 交给定时器慢慢转 90° */
                g_pipeAnimT0 = GetTickCount();
                gtk_start(hwnd, 20, GT_PIPE);
            } else if (g_gameKind == GAME_MEMO) {
                memo_click(hwnd, r, c);
                return;
            } else if (g_gameKind == GAME_MINE) {
                mine_reveal(r * g_mineC + c);
            } else if (g_gameKind == GAME_MATCH) {
                mt_click(r, c);
                gtk_start(hwnd, GT_MT_MS, GT_MT);
            } else if (g_gameKind == GAME_LINK) {
                lk_click(r, c);
                if (g_lkFxT > 0) SetTimer(hwnd, GT_LINK, 65, NULL);
            } else if (g_gameKind == GAME_TETRIS) {
                /* 方块只认键盘, 点盘面不做事 */
            } else if (g_gameKind == GAME_RUSH) {
                rush_click(hwnd, r, c);
            } else if (g_gameKind == GAME_SUDOKU) {
                if (g_sdHelp) { g_sdHelp = 0; g_sdHelpSeen = 1; }
                else sd_click(r, c);
            }
            InvalidateRect(hwnd, NULL, FALSE);
            return;
        }
    }

    dx = x - g_gDragX;
    dy = y - g_gDragY;
    if (g_gameKind == GAME_2048 && (abs(dx) > GS(26) || abs(dy) > GS(26))) {
        if (abs(dx) > abs(dy)) g2048_move(dx > 0 ? 3 : 0);
        else g2048_move(dy > 0 ? 2 : 1);
        InvalidateRect(hwnd, NULL, FALSE);
    }
}

static LRESULT CALLBACK game_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc;
        hdc = BeginPaint(hwnd, &ps);
        game_paint(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_APP + 8) {                      /* 动画 tick: 多媒体定时器投递过来的 */
        if (g_perfMode) {                         /* 动画 tick 的实际间隔单独记 */
            DWORD now;
            now = GetTickCount();
            if (g_perfTick[6]) {
                int gap;
                gap = (int)(now - g_perfTick[6]);
                if (g_animN < PERF_N) g_animGap[g_animN++] = gap;
                if (gap > g_animMax) g_animMax = gap;
            }
            g_perfTick[6] = now;
        }
        if (g_gTkKind == GT_PIPE) pipe_anim_step(hwnd);
        else if (g_gTkKind == GT_RUSH) ru_anim_step(hwnd);
        else if (g_gTkKind == GT_MT) mt_step(hwnd);
        return 0;
    }
    if (msg == WM_APP + 7 && g_perfMode) {        /* 多媒体定时器 tick */
        DWORD now;
        now = GetTickCount();
        if (g_perfTick[7]) {
            int gap;
            gap = (int)(now - g_perfTick[7]);
            if (g_timerN < PERF_N) g_timerGap[g_timerN++] = gap;
            if (gap > g_timerMax) g_timerMax = gap;
            if (gap > 24) g_timerLate++;
        }
        g_perfTick[7] = now;
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    if (msg == WM_LBUTTONDOWN) {
        POINT pt;
        RECT wr;
        int x;
        int y;
        x = LP_X(lp);
        y = LP_Y(lp);
        /* 先按右键再按左键 -> 快翻 */
        if (g_gameKind == GAME_MINE && !g_gWin && !g_mineOver && (wp & MK_RBUTTON)) {
            int r;
            int c;
            if (g_board_cell(x, y, &r, &c)) {
                mine_chord(r * g_mineC + c);
                g_mineChordHold = 2;
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
        }
        g_gDragX = x;
        g_gDragY = y;
        g_gDragging = 1;
        g_gDragTitle = 0;
        /* 顶部那一条(标题/角色)按下就能把窗口拖走; 按钮上按下不算 */
        if (y < GS(66) && !g_hit(&g_gClose, x, y) && !g_hit(&g_gPin, x, y)) {
            g_gDragTitle = 1;
            GetCursorPos(&pt);
            g_gDragPX = pt.x;
            g_gDragPY = pt.y;
            GetWindowRect(hwnd, &wr);
            g_gDragWX = wr.left;
            g_gDragWY = wr.top;
            SetCapture(hwnd);
        }
        /* 三消: 按下先记住格子, 等移动够远再判方向(手机划动那样) */
        if (g_gameKind == GAME_MATCH && !g_gDragTitle) {
            int r;
            int c;
            g_mtArm = 0;
            g_mtArmDone = 0;
            if (g_board_cell(x, y, &r, &c)) {
                g_mtArm = 1;
                g_mtArmR = r;
                g_mtArmC = c;
                SetCapture(hwnd);
            }
        }
        return 0;
    }
    if (msg == WM_MOUSEMOVE) {
        if (!g_gTracked) {
            TRACKMOUSEEVENT tme;
            tme.cbSize = sizeof(tme);
            tme.dwFlags = 0x00000002;     /* TME_LEAVE */
            tme.hwndTrack = hwnd;
            tme.dwHoverTime = 0;
            if (TrackMouseEvent(&tme)) g_gTracked = 1;
        }
        if (g_gDragging && g_gDragTitle) {
            POINT pt;
            GetCursorPos(&pt);
            SetWindowPos(hwnd, NULL, g_gDragWX + (pt.x - g_gDragPX),
                         g_gDragWY + (pt.y - g_gDragPY), 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        if (g_mtArm && !g_mtArmDone && g_gameKind == GAME_MATCH) {
            int mx;
            int my;
            mx = LP_X(lp) - g_gDragX;
            my = LP_Y(lp) - g_gDragY;
            if (abs(mx) > GS(13) || abs(my) > GS(13)) {   /* 够远才算划动 */
                int nr;
                int nc;
                nr = g_mtArmR;
                nc = g_mtArmC;
                if (abs(mx) > abs(my)) nc += (mx > 0) ? 1 : -1;
                else nr += (my > 0) ? 1 : -1;
                g_mtArmDone = 1;
                if (nr >= 0 && nr < MT_N && nc >= 0 && nc < MT_N) {
                    mt_begin(g_mtArmR * MT_N + g_mtArmC, nr * MT_N + nc);
                    gtk_start(hwnd, GT_MT_MS, GT_MT);
                    InvalidateRect(hwnd, NULL, FALSE);
                }
            }
        }
        /* 按钮 hover: 只有"换了一颗"才刷一次, 鼠标在同颗上滑动不产生重绘 */
        if (!g_gDragging && !g_gDragTitle) {
            int hx;
            int hy;
            int hot;

            hx = LP_X(lp);
            hy = LP_Y(lp);
            hot = 0;
            if (g_hit(&g_gClose, hx, hy)) hot = 1;
            else if (g_hit(&g_gPin, hx, hy)) hot = 2;
            else if (g_gNext.w > 0 && g_hit(&g_gNext, hx, hy)) hot = 4;
            else if (g_hit(&g_gRestart, hx, hy)) hot = 3;
            else if (g_gSwap.w > 0 && g_hit(&g_gSwap, hx, hy)) hot = 5;
            else if (g_gUndo.w > 0 && g_hit(&g_gUndo, hx, hy)) hot = 6;
            else if (g_gHelp.w > 0 && g_hit(&g_gHelp, hx, hy)) hot = 7;
            if (hot != g_gHotId) {
                g_gHotId = hot;
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;
    }
    if (msg == WM_MOUSELEAVE) {
        if (g_gHotId) {
            g_gHotId = 0;
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }
    if (msg == WM_LBUTTONUP) {
        int x;
        int y;
        if (g_mineChordHold) {            /* 快翻那两个键的抬起不算点击 */
            g_mineChordHold--;
            g_gDragging = 0;
            g_gDragTitle = 0;
            return 0;
        }
        x = LP_X(lp);
        y = LP_Y(lp);
        if (g_mtArm) {                    /* 三消: 没划动就按点击处理 */
            if (!g_mtArmDone) game_click(hwnd, x, y);
            ReleaseCapture();
            g_mtArm = 0;
            g_mtArmDone = 0;
            g_gDragging = 0;
            g_gDragTitle = 0;
            return 0;
        }
        if (g_gDragTitle) ReleaseCapture();
        if (g_gDragging && !g_gDragTitle) game_click(hwnd, x, y);
        g_gDragging = 0;
        g_gDragTitle = 0;
        return 0;
    }
    if (msg == WM_KEYDOWN) {
        int dir;
        dir = -1;
        if (wp == VK_ESCAPE) {
            DestroyWindow(hwnd);
            return 0;
        }
        if (wp == VK_LEFT) dir = 0;
        else if (wp == VK_UP) dir = 1;
        else if (wp == VK_DOWN) dir = 2;
        else if (wp == VK_RIGHT) dir = 3;
        else if (wp == 'R' || wp == 'r') {
            if (g_gameKind == GAME_SOKO) soko_new(g_sokoLv);
            else if (g_gameKind == GAME_PIPE) pipe_new(g_pipeLv);
            else if (g_gameKind == GAME_MATCH) mt_new(g_mtLv);
            else game_setup(g_gameKind);
            game_layout();
            rec_begin();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        if (g_gameKind == GAME_2048 && (wp == VK_BACK || wp == 'Z' || wp == 'z')) {
            g2048_undo();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        if (g_gameKind == GAME_RUSH && (wp == 'Z' || wp == 'z' || wp == VK_BACK)) {
            rush_undo(hwnd);
            return 0;
        }
        if (g_gameKind == GAME_SUDOKU) {
            if (g_sdHelp && (wp == '1' || wp == VK_ESCAPE)) {
                g_sdHelp = 0;
                g_sdHelpSeen = 1;
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (wp >= '1' && wp <= '9') {
                sd_input(wp - '0');
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (wp == VK_BACK || wp == VK_DELETE) {
                sd_input(0);
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (dir >= 0) {
                int r = g_sdSel / 9;
                int c = g_sdSel % 9;
                if (dir == 0) c = (c + 8) % 9;
                else if (dir == 3) c = (c + 1) % 9;
                else if (dir == 1) r = (r + 8) % 9;
                else r = (r + 1) % 9;
                g_sdSel = r * 9 + c;
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            return 0;
        }
        if (g_gameKind == GAME_RUSH && dir >= 0) {
            rush_key(hwnd, dir);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        if (g_gameKind == GAME_RUSH && (wp == VK_SPACE || wp == VK_RETURN)) {
            rush_drive(hwnd);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        if (g_gameKind == GAME_TETRIS && wp == VK_SPACE) {
            tet_hard();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        if (dir >= 0) {
            if (g_gameKind == GAME_TETRIS) {
                if (dir == 0) tet_move(-1);
                else if (dir == 3) tet_move(1);
                else if (dir == 2) tet_down();
                else tet_rot();
            } else if (g_gameKind == GAME_2048) {
                g2048_move(dir);
            } else if (g_gameKind == GAME_SOKO) {
                int dr;
                int dc;
                dr = (dir == 1) ? -1 : ((dir == 2) ? 1 : 0);
                dc = (dir == 0) ? -1 : ((dir == 3) ? 1 : 0);
                soko_move(dr, dc);
            } else if (g_gameKind == GAME_PUZ) {
                int er;
                int ec;
                int i;
                er = -1;
                ec = -1;
                for (i = 0; i < 16; i++) if (!g_tile[i]) { er = i / 4; ec = i % 4; }
                if (er >= 0) {
                    int tr;
                    int tc;
                    tr = er + ((dir == 1) ? -1 : ((dir == 2) ? 1 : 0));
                    tc = ec + ((dir == 0) ? -1 : ((dir == 3) ? 1 : 0));
                    if (tr >= 0 && tr < 4 && tc >= 0 && tc < 4) puz_click(tr, tc);
                }
            }
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }
    if (msg == WM_TIMER) {
        if (g_perfMode && (wp < 8 || wp == 98)) {   /* 定时器实际间隔: 迟到多少一眼看到 */
            DWORD now;
            int pid;
            now = GetTickCount();
            pid = (wp == 98) ? 7 : (int)wp;           /* 98 = 16ms 压测, 记在 7 号槽 */
            if (g_perfTick[pid]) {
                int gap;
                gap = (int)(now - g_perfTick[pid]);
                if (g_timerN < PERF_N) g_timerGap[g_timerN++] = gap;
                if (gap > g_timerMax) g_timerMax = gap;
                if (g_timerPeriod && gap > g_timerPeriod + g_timerPeriod / 2) g_timerLate++;
            }
            g_perfTick[pid] = now;
        }
        if (wp == 98 && g_perfMode) {         /* 压测: 每 16ms 要求重绘一次, 看管线能不能顶住 60fps */
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        if (wp == 99 && g_perfMode) {         /* 采够 5 秒自己关, 顺手落 gperf.txt */
            DestroyWindow(hwnd);
            return 0;
        }
        if (wp == GT_RUSH_BLK) {
            KillTimer(hwnd, GT_RUSH_BLK);
            g_ruBlock = -1;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        if (wp == GT_MEMO) memo_timer(hwnd);
        else if (wp == GT_PIPE) pipe_anim_step(hwnd);
        else if (wp == GT_MT) mt_step(hwnd);
        else if (wp == GT_TET) {
            int ms;
            if (g_gameKind == GAME_TETRIS && !g_tetOver) {
                tet_down();
                ms = 720 - (g_tetLv - 1) * 55;
                if (ms < 110) ms = 110;
                if (ms != g_tetMs) { g_tetMs = ms; SetTimer(hwnd, GT_TET, ms, NULL); }
            }
            InvalidateRect(hwnd, NULL, FALSE);
        } else if (wp == GT_LINK) {
            if (g_lkFxT > 0) g_lkFxT--;
            if (g_lkFxT <= 0) KillTimer(hwnd, GT_LINK);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }
    if (msg == WM_RBUTTONDOWN) {
        int r2;
        int c2;
        if (g_gameKind == GAME_MINE && !g_gWin && !g_mineOver && (wp & MK_LBUTTON)) {
            if (g_board_cell(LP_X(lp), LP_Y(lp), &r2, &c2)) {
                mine_chord(r2 * g_mineC + c2);
                g_mineChordHold = 2;
                g_gDragging = 0;
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;
    }
    if (msg == WM_RBUTTONUP) {
        int r;
        int c;
        int k;
        if (g_mineChordHold) {
            g_mineChordHold--;
            return 0;
        }
        if (g_gameKind == GAME_MINE && !g_gWin && !g_mineOver && !g_mineFirst &&
            g_board_cell(LP_X(lp), LP_Y(lp), &r, &c)) {
            k = r * g_mineC + c;
            if (!g_mineUp[k]) {
                g_mineFlag[k] = (unsigned char)(g_mineFlag[k] ? 0 : 1);
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;
    }
    if (msg == WM_DESTROY) {
        KillTimer(hwnd, GT_MEMO);
        gtk_stop();
        gtk_stop();
        KillTimer(hwnd, GT_TET);
        KillTimer(hwnd, GT_LINK);
        g_tetMs = 0;
        g_pipeAnimIdx = -1;
        if (g_perfTickId) { timeKillEvent((UINT)g_perfTickId); g_perfTickId = 0; g_perfWnd = NULL; }
        perf_dump();
        timeEndPeriod(1);
        rec_flush();
        game_buf_free();
        g_gWnd = NULL;
        if (g_petParked && g_hwnd) {       /* 游戏关了, 桌宠回来 */
            g_petParked = 0;
            ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
            render_scene(now_sec());
            present();
            sync_timer();
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* ---- 关卡游戏的公共入口: 免得重开/下一关/标题/按钮四处分头写一遍 if-else ---- */
static int game_has_lv(void)
{
    return g_gameKind == GAME_SOKO || g_gameKind == GAME_PIPE ||
           g_gameKind == GAME_RUSH || g_gameKind == GAME_SUDOKU || g_gameKind == GAME_MATCH ||
           g_gameKind == GAME_LINK;
}

static int game_cur_lv(void)
{
    if (g_gameKind == GAME_SOKO) return g_sokoLv;
    if (g_gameKind == GAME_PIPE) return g_pipeLv;
    if (g_gameKind == GAME_MATCH) return g_mtLv;
    if (g_gameKind == GAME_LINK) return g_lkLv;
    if (g_gameKind == GAME_RUSH) return g_ruLv;
    if (g_gameKind == GAME_SUDOKU) return g_sdLv;
    return 0;
}

static int game_lv_count(void)
{
    if (g_gameKind == GAME_SOKO) return SOKO_LV_COUNT;
    if (g_gameKind == GAME_PIPE) return PIPE_COUNT;
    if (g_gameKind == GAME_MATCH) return MT_LV_COUNT + 1;   /* 末尾多一个无限模式 */
    if (g_gameKind == GAME_LINK) return LK_LV_COUNT;
    if (g_gameKind == GAME_RUSH) return RUSH_LV_COUNT;
    if (g_gameKind == GAME_SUDOKU) return SD_LV_COUNT;
    return 0;
}

static void game_go_lv(int lv)
{
    if (g_gameKind == GAME_SOKO) soko_new(lv);
    else if (g_gameKind == GAME_PIPE) pipe_new(lv);
    else if (g_gameKind == GAME_MATCH) mt_new(lv);
    else if (g_gameKind == GAME_LINK) lk_new(lv);
    else if (g_gameKind == GAME_RUSH) rush_new(lv);
    else if (g_gameKind == GAME_SUDOKU) sd_new(lv);
}

static void game_setup(int kind)
{
    if (kind < 1 || kind > GAME_COUNT) kind = 1;
    g_gameKind = kind;
    g_gByExtra = (kind == GAME_RUSH) ? 6 : 0;
    g_gVW = GW_W0;                     /* 每款重新算一次, 别带上上一款的宽度 */
    g_gBW = GB_W0;
    if (kind == GAME_2048) {
        g_br = 4;
        g_bc = 4;
        g_gHint = S_GAME_HINT_2048;
        g2048_new();
    } else if (kind == GAME_PUZ) {
        g_br = 4;
        g_bc = 4;
        g_gHint = S_GAME_HINT_PUZ;
        puz_new();
    } else if (kind == GAME_SOKO) {
        g_gHint = S_GAME_HINT_SOKO;
        soko_new(0);                   /* 盘面行列由关卡自己定 */
    } else if (kind == GAME_PIPE) {
        g_br = 6;
        g_bc = 6;
        g_gHint = S_GAME_HINT_PIPE;
        pipe_new(0);
    } else if (kind == GAME_MEMO) {
        g_br = 4;
        g_bc = 4;
        g_gHint = S_GAME_HINT_MEMO;
        memo_new();
    } else if (kind == GAME_MATCH) {
        g_br = MT_N;
        g_bc = MT_N;
        g_gHint = S_GAME_HINT_MATCH;
        mt_new(0);
    } else if (kind == GAME_TETRIS) {
        g_br = TET_H;
        g_bc = TET_W;
        g_gHint = S_GAME_HINT_TETRIS;
        tet_new();
    } else if (kind == GAME_LINK) {
        g_br = LK_R;
        g_bc = LK_C;
        g_gHint = S_GAME_HINT_LINK;
        lk_new(0);
    } else if (kind == GAME_RUSH) {
        g_br = RUSH_N;
        g_bc = RUSH_N;
        g_gBW = RUSH_N * 38;           /* 8 格 38px = 304 */
        g_gHint = S_GAME_HINT_RUSH;
        rush_new(0);
    } else if (kind == GAME_SUDOKU) {
        g_br = SD_N;
        g_bc = SD_N;
        g_gBW = SD_N * 33;             /* 9 格 33px = 297 */
        g_gHint = S_GAME_HINT_SUDOKU;
        sd_new(0);
    } else {
        g_br = g_mineR;                /* 30×16 = Windows 高级版 */
        g_bc = g_mineC;
        g_gBW = g_mineC * 18;          /* 一格 18px, 30 列共 540 */
        g_gVW = g_gBW + 40;
        g_gHint = S_GAME_HINT_MINE;
        mine_new();
    }
    rec_begin();
}

static void game_sync_timer(HWND h)
{
    int ms;

    if (!h) return;
    if (g_gameKind == GAME_TETRIS) {
        ms = 720 - (g_tetLv - 1) * 55;
        if (ms < 110) ms = 110;
        g_tetMs = ms;
        SetTimer(h, GT_TET, ms, NULL);
    } else {
        KillTimer(h, GT_TET);
        g_tetMs = 0;
    }
}

static void game_open(int kind)
{
    WNDCLASSEXW wc;
    int vx;
    int vy;
    int vw;
    int vh;
    int x;
    int y;

    if (kind < 1 || kind > GAME_COUNT) kind = 1;
    if (g_perfMode) g_perfT0 = GetTickCount();
    if (g_gWnd) {
        if (kind != g_gameKind) {          /* 同一款只拉回前面, 别把玩到一半的盘清了 */
            game_setup(kind);
            game_layout();
            SetWindowPos(g_gWnd, g_gTopMost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0,
                         GS(g_gVW), game_win_h(), SWP_NOMOVE | SWP_NOACTIVATE);
            game_region(g_gWnd, GS(g_gVW), game_win_h());
            game_sync_timer(g_gWnd);
            InvalidateRect(g_gWnd, NULL, FALSE);
        }
        SetForegroundWindow(g_gWnd);
        return;
    }

    game_setup(kind);
    game_layout();

    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = game_proc;
    wc.hInstance = g_inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = L"ZetaPetGame";
    RegisterClassExW(&wc);

    if (!work_rect_at(g_winX, g_winY, &vx, &vy, &vw, &vh)) get_virtual_rect(&vx, &vy, &vw, &vh);
    x = vx + (vw - GS(g_gVW)) / 2;
    y = vy + (vh - game_win_h()) / 2;
    if (x < vx) x = vx;
    if (y < vy) y = vy;

    g_gWnd = CreateWindowExW(WS_EX_TOOLWINDOW, L"ZetaPetGame", L"ZetaPetGame",
                             WS_POPUP, x, y, GS(g_gVW), game_win_h(), NULL, NULL, g_inst, NULL);
    if (!g_gWnd) {
        dbg_log("game: window failed");
        return;
    }
    if (g_perfMode) g_msWin = (int)(GetTickCount() - g_perfT0);
    if (g_gTopMost)
        SetWindowPos(g_gWnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (!g_gFont)
        g_gFont = CreateFontW(-GS(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                              DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
    if (!g_gFontBig)
        g_gFontBig = CreateFontW(-GS(22), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                                 DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
    if (g_perfMode) g_msFont = (int)(GetTickCount() - g_perfT0);
    /* 预热: 首帧慢的不是游戏逻辑, 是第一次建后备位图、第一次光栅化字形、
       第一次调 GDI+ 画角色. 在窗口显示之前先用屏幕 DC 完整画两帧, 把这些一次性的钱付掉,
       用户看到的第一个像素就已经是稳态帧. warm1=冷, warm2=稳态, 两者之差就是原来那一下卡 */
    {
        HDC sdc;
        HDC wdc;
        LONGLONG w0;

        sdc = GetDC(NULL);
        w0 = qpc_now();
        wdc = game_buf_get(sdc, GS(g_gVW), game_win_h());
        if (wdc) game_draw(wdc, GS(g_gVW), game_win_h());
        if (g_perfMode) g_msWarm1 = qpc_us(w0, qpc_now()) / 1000;
        w0 = qpc_now();
        if (wdc) game_draw(wdc, GS(g_gVW), game_win_h());
        if (g_perfMode) g_msWarm2 = qpc_us(w0, qpc_now()) / 1000;
        if (sdc) ReleaseDC(NULL, sdc);
    }
    game_region(g_gWnd, GS(g_gVW), game_win_h());
    timeBeginPeriod(1);                    /* 定时器精度 15.6ms -> 1ms: 20ms 的动画 tick 别再被量化成 30/45ms */
    if (g_gameKind == GAME_PIPE) g_timerPeriod = 20;
    else if (g_gameKind == GAME_MATCH) g_timerPeriod = GT_MT_MS;
    else if (g_gameKind == GAME_TETRIS) g_timerPeriod = 720;
    game_sync_timer(g_gWnd);
    if (g_hwnd && !g_petParked) {          /* 先藏桌宠再显示游戏: 少一次 DWM 合成抖动 */
        ShowWindow(g_hwnd, SW_HIDE);
        g_petParked = 1;
    }
    ShowWindow(g_gWnd, SW_SHOW);
    SetForegroundWindow(g_gWnd);
    if (g_perfMode) {
        g_msShow = (int)(GetTickCount() - g_perfT0);
        g_perfWnd = g_gWnd;
        g_perfTickId = (int)timeSetEvent(16, 1, perf_anim_cb, 0, TSE_TIME_PERIODIC);
        SetTimer(g_gWnd, 99, 5000, NULL);
    }
    dbg_log("game opened");
}

static void reminder_panel_open(void)
{
    WNDCLASSEXW wc;
    SYSTEMTIME st;
    char buf[32];
    char b2[32];
    int w;
    int h;
    int vx;
    int vy;
    int vw;
    int vh;
    int x;
    int y;

    if (g_remWnd) {                       /* 已经开着就拉到前面, 不重复建 */
        SetForegroundWindow(g_remWnd);
        return;
    }

    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = rem_proc;
    wc.hInstance = g_inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = L"ZetaPetReminderWindow";
    RegisterClassExW(&wc);

    g_remS = g_uiScale;
    w = RS(REM_W);
    h = RS(REM_H);
    if (!work_rect_at(g_winX, g_winY, &vx, &vy, &vw, &vh)) get_virtual_rect(&vx, &vy, &vw, &vh);
    x = vx + (vw - w) / 2;
    y = vy + (vh - h) / 2;
    if (x < vx) x = vx;
    if (y < vy) y = vy;

    g_remWnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                               L"ZetaPetReminderWindow", L"ZetaPetReminder", WS_POPUP,
                               x, y, w, h, NULL, NULL, g_inst, NULL);
    if (!g_remWnd) {
        dbg_log("reminder: window failed");
        return;
    }

    g_remFont = CreateFontW(-RS(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                            DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
    g_remFontTitle = CreateFontW(-RS(16), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                 DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");

    GetLocalTime(&st);
    sprintf(buf, "%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
    sprintf(b2, "%02d:%02d:00", st.wHour, st.wMinute);
    g_remDateEdit = rem_make_edit(g_remWnd, IDC_REM_DATE, 16, 42, 268, 26, buf, 1);
    g_remTimeEdit = rem_make_edit(g_remWnd, IDC_REM_TIME, 16, 76, 268, 26, b2, 2);
    g_remTextEdit = rem_make_edit(g_remWnd, IDC_REM_TEXT, 16, 200, 268, 26, S_REM_LBL_TEXT, 0);
    if (g_remDateEdit) SetWindowTextA(g_remDateEdit, buf);
    if (g_remTimeEdit) SetWindowTextA(g_remTimeEdit, b2);

    g_remErr[0] = 0;
    g_remHoverRow = -1;
    g_remConfirmRow = -1;
    g_remEditSlot = -1;
    g_remTracked = 0;
    g_remCurH = h;
    rem_layout();
    rem_set_region(g_remWnd, w, g_remCurH);

    ShowWindow(g_remWnd, SW_SHOW);
    SetForegroundWindow(g_remWnd);
    if (g_remDateEdit) SetFocus(g_remDateEdit);
    dbg_log("reminder panel opened");
}

/* 资源里注入的图标 (add_version_res.py 注入, RT_GROUP_ICON id 101) */
static HICON load_app_icon(int size)
{
    return (HICON)LoadImageA(g_inst, (LPCSTR)(INT_PTR)101, IMAGE_ICON,
                             size, size, LR_SHARED);
}

static HICON create_tray_icon(void)
{
    HICON fromRes = load_app_icon(GetSystemMetrics(SM_CXSMICON));
    if (fromRes) return fromRes;    /* 注入失败才走自绘兜底 */
    {
    GpBitmap *bmp = NULL;
    GpGraphics *g = NULL;
    GpBrush *b1 = NULL;
    GpBrush *b2 = NULL;
    GpBrush *b3 = NULL;
    GpBrush *b4 = NULL;
    GpPen *p1 = NULL;
    GpRect rect;
    GpBitmapData data;
    BITMAPINFO bmi;
    HBITMAP color;
    HBITMAP mask;
    BYTE *bits = NULL;
    HICON icon;
    ICONINFO ii;
    int y;
    int x;
    int a;
    BYTE *src;
    BYTE *dst;

    if (GdipCreateBitmapFromScan0(32, 32, 0, GP_PIXELFORMAT_32BPP_ARGB, NULL, &bmp) != GP_OK) return NULL;
    GdipGetImageGraphicsContext(bmp, &g);
    GdipSetCompositingMode(g, GP_COMPOSITING_SOURCE_COPY);
    GdipGraphicsClear(g, 0x00000000);
    GdipSetCompositingMode(g, 0);
    GdipSetSmoothingMode(g, GP_SMOOTHING_ANTIALIAS);

    GdipCreateSolidFill(C_WHITE, &b1);
    GdipCreateSolidFill(C_VISOR, &b2);
    GdipCreateSolidFill(C_EYE, &b3);
    GdipCreateSolidFill(C_ANT, &b4);
    GdipFillEllipse(g, b1, 3.0f, 6.0f, 26.0f, 24.0f);
    round_rect(g, b2, 6.0f, 10.0f, 20.0f, 15.0f, 5.0f);
    GdipCreatePen1(C_EYE, 2.0f, GP_UNIT_PIXEL, &p1);
    arc_stroke(g, p1, 9.0f, 14.0f, 6.0f, 5.0f);
    arc_stroke(g, p1, 17.0f, 14.0f, 6.0f, 5.0f);
    GdipFillEllipse(g, b4, 2.0f, 1.0f, 4.0f, 4.0f);
    GdipFillEllipse(g, b4, 26.0f, 1.0f, 4.0f, 4.0f);

    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = 32;
    bmi.bmiHeader.biHeight = -32;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    color = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);

    rect.X = 0; rect.Y = 0; rect.Width = 32; rect.Height = 32;
    memset(&data, 0, sizeof(data));
    if (color && GdipBitmapLockBits(bmp, &rect, GP_IMAGE_LOCK_READ, GP_PIXELFORMAT_32BPP_ARGB, &data) == GP_OK) {
        for (y = 0; y < 32; y++) {
            src = (BYTE *)data.Scan0 + (long)y * data.Stride;
            dst = bits + (long)y * 128;
            for (x = 0; x < 32; x++) {
                a = src[3];
                if (a == 0) { dst[0] = 0; dst[1] = 0; dst[2] = 0; dst[3] = 0; }
                else {
                    dst[0] = (BYTE)((src[0] * a + 127) / 255);
                    dst[1] = (BYTE)((src[1] * a + 127) / 255);
                    dst[2] = (BYTE)((src[2] * a + 127) / 255);
                    dst[3] = (BYTE)a;
                }
                src += 4;
                dst += 4;
            }
        }
        GdipBitmapUnlockBits(bmp, &data);
    }
    mask = CreateBitmap(32, 32, 1, 1, NULL);
    ii.fIcon = TRUE;
    ii.xHotspot = 0;
    ii.yHotspot = 0;
    ii.hbmMask = mask;
    ii.hbmColor = color;
    icon = CreateIconIndirect(&ii);
    DeleteObject(mask);
    if (color) DeleteObject(color);
    GdipDeletePen(p1);
    GdipDeleteBrush(b1);
    GdipDeleteBrush(b2);
    GdipDeleteBrush(b3);
    GdipDeleteBrush(b4);
    GdipDeleteGraphics(g);
    GdipDisposeImage((GpImage *)bmp);
    return icon;
    }
}

static void tray_add(void)
{
    PetNidW nid;
    memset(&nid, 0, sizeof(nid));
    nid.cbSize = sizeof(PetNidW);
    nid.hWnd = g_hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = MSG_TRAY;
    nid.hIcon = g_trayIcon;
    lstrcpynW(nid.szTip, wide(S_TRAY_TIP), 63);
    g_trayAdded = (int)Shell_NotifyIconW(NIM_ADD, &nid);
}

static void tray_remove(void)
{
    PetNidW nid;
    if (!g_trayAdded) return;
    memset(&nid, 0, sizeof(nid));
    nid.cbSize = sizeof(PetNidW);
    nid.hWnd = g_hwnd;
    nid.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    g_trayAdded = 0;
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    POINT cur;
    int dx;
    int dy;

    switch (msg) {
    case WM_CREATE:
        SetTimer(hwnd, 1, 40, NULL);
        DragAcceptFiles(hwnd, TRUE);      /* 收 .exe/.lnk: 拖到宠物身上就进快捷列表 */
        return 0;

    case WM_DPICHANGED:
        {
            /* 换显示器/改缩放: DPI 变了, 画布尺寸和字体都得重来一遍 */
            Surface nsurf;
            Surface osurf;

            compute_scale();          /* 内部重读 LOGPIXELSY */
            if (surface_create(&nsurf, g_winW, g_winH)) {
                osurf = g_pet;
                g_pet = nsurf;        /* 新表面接管, 再释放旧的, 中间不空窗 */
                surface_free(&osurf);
            }
            clamp_to_screen();
            SetWindowPos(hwnd, HWND_TOPMOST, g_winX, g_winY, g_winW, g_winH, SWP_NOACTIVATE);
            render_scene(now_sec());
            present();
            bubble_update(now_sec());
            sync_timer();
        }
        return 0;

    case WM_DROPFILES:
        {
            char dname[CUST_NAME_MAX];
            char dbuf[96];
            int added;

            added = drop_add_files((void *)wp, dname, sizeof(dname));
            if (added > 0) {
                sprintf(dbuf, "%s%s", dname, S_FB_ADDED_SUF);
                show_bubble(dbuf);
                render_scene(now_sec());
                present();
            }
            DragFinish((void *)wp);
        }
        return 0;

    case WM_TIMER:
        if (wp == 1) {
            double t = now_sec();
            /* 拖动中的位置由 WM_MOUSEMOVE 直接 SetWindowPos 驱动,
               这里不再整帧重绘, 免得每 16ms 上传一次全窗口 DIB 拖慢手感 */
            if (g_dragging) return 0;
            if (g_gWnd) {   /* 游戏开着: 主窗口一律不刷新, 把 CPU 让给游戏 */
                tick_reminders();
                return 0;
            }
            tick_behavior(t);       /* 自主行为: 推进进行中的, 调度新的 */
            render_scene(t);
            present_tick();         /* 只有眼睛在动时走局部上屏 */
            bubble_update(t);
            tick_rest(0);
            tick_reminders();
            sync_timer();
        }
        return 0;

    case WM_LBUTTONDOWN:
        g_dragging = 1;
        g_dragMoved = 0;
        beh_cancel();               /* 抓起来就打断自主行为 */
        GetCursorPos(&g_dragFrom);
        g_winFrom.x = g_winX;
        g_winFrom.y = g_winY;
        SetCapture(hwnd);
        sync_timer();       /* 空闲时是 1fps, 不切回来拖动就要等一秒 */
        return 0;

    case WM_MOUSEMOVE:
        if (g_dragging) {
            GetCursorPos(&cur);
            dx = cur.x - g_dragFrom.x;
            dy = cur.y - g_dragFrom.y;
            if (!g_dragMoved && (dx * dx + dy * dy) > 16) g_dragMoved = 1;
            if (g_dragMoved) {
                g_winX = g_winFrom.x + dx;
                g_winY = g_winFrom.y + dy;
                clamp_to_screen();
                /* 位置当场生效: 不等下一帧重绘, 窗口直接跟手 */
                SetWindowPos(hwnd, NULL, g_winX, g_winY, 0, 0,
                             SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                if (g_bubbleOn) bubble_update(now_sec());   /* 气泡跟着角色走 */
            }
        }
        return 0;

    case WM_LBUTTONUP:
        if (g_dragging) {
            g_dragging = 0;
            ReleaseCapture();
            if (g_dragMoved) {
                POINT rpt;
                GetCursorPos(&rpt);
                snap_to_edge();
                beh_after_drop(rpt.x, rpt.y);   /* 空白桌面 -> 竹蜻蜓; 贴墙 -> 爬 */
                config_save();     /* 拖到哪儿要记住 */
            } else {
                start_tap();
            }
            sync_timer();
        }
        return 0;

    case WM_LBUTTONDBLCLK:
        /* 双击: 打开便笺。第一次 UP 已给过一次 tap 反馈, 这里直接弹窗 */
        ReleaseCapture();
        g_dragging = 0;
        beh_cancel();
        note_open();
        return 0;

    case WM_MOUSEWHEEL:
        {
            int delta;
            delta = (int)(short)((wp >> 16) & 0xFFFF);
            if (delta > 0) apply_scale_delta(0.05f);
            else if (delta < 0) apply_scale_delta(-0.05f);
            dbg_log("wheel received");
        }
        return 0;

    case WM_RBUTTONUP:
        dbg_log("rbutton up received");
        menu_open();
        return 0;

    case MSG_TRAY:
        if (lp == WM_RBUTTONUP) menu_open();
        else if (lp == WM_LBUTTONUP) {
            if (IsWindowVisible(hwnd)) ShowWindow(hwnd, SW_HIDE);
            else ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        }
        return 0;

    case WM_HOTKEY:
        if (wp == ID_HOTKEY) {
            if (IsWindowVisible(hwnd)) ShowWindow(hwnd, SW_HIDE);
            else ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        }
        return 0;

    case WM_DISPLAYCHANGE:
        clamp_to_screen();
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, 1);
        config_save();            /* 退出前落盘: 皮肤/缩放/位置 */
        if (g_bubWnd) DestroyWindow(g_bubWnd);
        g_bubWnd = NULL;
        surface_free(&g_bub);
        tray_remove();
        UnregisterHotKey(hwnd, ID_HOTKEY);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

static void ensure_dpi_aware(void)
{
    /* 优先 Per-Monitor v2: 单屏时跟 v1 没差别, 但把窗口拖到另一块不同缩放的屏幕时,
       系统不会拿一张放大过的位图糊上去 —— 字和线条保持锐利.
       老系统逐级退化: v2 -> per-monitor -> system aware */
    typedef BOOL (WINAPI *PFN_SPDAC)(void *);
    typedef HRESULT (WINAPI *PFN_SPDAW)(int);
    typedef BOOL (WINAPI *PFN_SPDA)(void);
    PFN_SPDAC spdac;
    PFN_SPDAW spdaw;
    PFN_SPDA spda;
    HMODULE shcore;

    spdac = (PFN_SPDAC)GetProcAddress(GetModuleHandleA("user32.dll"),
                                      "SetProcessDpiAwarenessContext");
    if (spdac && spdac((void *)-4)) return;          /* PER_MONITOR_AWARE_V2 */
    shcore = LoadLibraryA("shcore.dll");
    if (shcore) {
        spdaw = (PFN_SPDAW)GetProcAddress(shcore, "SetProcessDpiAwareness");
        if (spdaw && spdaw(2) == 0) return;          /* PROCESS_PER_MONITOR_DPI_AWARE */
    }
    spda = (PFN_SPDA)GetProcAddress(GetModuleHandleA("user32.dll"), "SetProcessDPIAware");
    if (spda) spda();
}

static void run_selftest(void)
{
    FILE *f;
    int y;
    int x;
    int a;
    BYTE *p;
    int total = 0;
    int opaque = 0;

    f = fopen("selftest.txt", "w");
    if (!f) return;
    fprintf(f, "init_gfx=%d\n", init_gfx());
    compute_scale();
    fprintf(f, "dpi_scale=%.2f render_scale=%.2f surface=%dx%d\n", g_dpiScale, g_scale, g_winW, g_winH);
    if (!surface_create(&g_pet, g_winW, g_winH)) { fprintf(f, "FAIL: no surface\n"); fclose(f); return; }
    render_scene(now_sec());
    for (y = 0; y < g_pet.h; y++) {
        p = g_pet.bits + (long)y * g_pet.stride;
        for (x = 0; x < g_pet.w; x++) {
            a = p[3];
            if (a > 0) total++;
            if (a > 200) opaque++;
            p += 4;
        }
    }
    fprintf(f, "drawn_pixels=%d opaque_pixels=%d total=%d\n", total, opaque, g_winW * g_winH);
    fprintf(f, "RESULT=%s\n", (total > g_winW * g_winH / 20 && total < g_winW * g_winH * 0.9) ? "PASS" : "FAIL");
    fclose(f);
}

static void save_bmp32(const char *path, void *bits, int w, int h, int stride)
{
    FILE *f;
    BITMAPFILEHEADER fh;
    BITMAPINFOHEADER ih;
    int y;
    unsigned char *p;

    f = fopen(path, "wb");
    if (!f) return;
    memset(&ih, 0, sizeof(ih));
    ih.biSize = sizeof(ih);
    ih.biWidth = w;
    ih.biHeight = h;
    ih.biPlanes = 1;
    ih.biBitCount = 32;
    ih.biCompression = BI_RGB;
    ih.biSizeImage = w * h * 4;
    memset(&fh, 0, sizeof(fh));
    fh.bfType = 0x4D42;
    fh.bfSize = (DWORD)(sizeof(fh) + sizeof(ih) + w * h * 4);
    fh.bfOffBits = (DWORD)(sizeof(fh) + sizeof(ih));
    fwrite(&fh, sizeof(fh), 1, f);
    fwrite(&ih, sizeof(ih), 1, f);
    for (y = h - 1; y >= 0; y--) {
        p = (unsigned char *)bits + (long)y * stride;
        fwrite(p, 4, (unsigned)w, f);
    }
    fclose(f);
}

/* 在屏幕上抓自己所在的区域, 用真实屏幕像素证明窗口是否真的可见 */
static void run_shot(void)
{
    WNDCLASSEX wc;
    BITMAPINFO bmi;
    void *bits = NULL;
    HBITMAP dib;
    HDC sdc;
    HDC mdc;
    char buf[160];
    int x;
    int y;
    int nonzero = 0;
    unsigned char *p;
    unsigned char *p0;
    unsigned ref0;
    unsigned ref1;
    unsigned ref2;

    if (!init_gfx()) return;
    compute_scale();
    if (!surface_create(&g_pet, g_winW, g_winH)) return;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "ZetaPetWindow";
    RegisterClassEx(&wc);

    g_winX = GetSystemMetrics(SM_CXSCREEN) - g_winW - 48;
    g_winY = GetSystemMetrics(SM_CYSCREEN) - g_winH - 96;
    sprintf(buf, "shot: screen=%d,%d scale=%.2f at=%d,%d size=%dx%d",
            GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), g_scale, g_winX, g_winY, g_winW, g_winH);
    dbg_log(buf);
    g_hwnd = CreateWindowEx(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                            "ZetaPetWindow", "ZetaPet", WS_POPUP,
                            g_winX, g_winY, g_winW, g_winH, NULL, NULL, GetModuleHandleA(NULL), NULL);
    if (!g_hwnd) { dbg_log("shot: window creation failed"); return; }
    render_scene(now_sec());
    present();
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    Sleep(300);
    render_scene(now_sec());
    present();
    Sleep(500);

    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = g_winW;
    bmi.bmiHeader.biHeight = -g_winH;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    dib = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    sdc = GetDC(NULL);
    mdc = CreateCompatibleDC(sdc);
    SelectObject(mdc, dib);
    BitBlt(mdc, 0, 0, g_winW, g_winH, sdc, g_winX, g_winY, SRCCOPY);

    p0 = (unsigned char *)bits;
    ref0 = p0[0];
    ref1 = p0[1];
    ref2 = p0[2];
    for (y = 0; y < g_winH; y++) {
        for (x = 0; x < g_winW; x++) {
            p = (unsigned char *)bits + (long)y * g_winW * 4 + x * 4;
            if (p[0] != ref0 || p[1] != ref1 || p[2] != ref2) nonzero++;
        }
    }
    save_bmp32("screen-crop.bmp", bits, g_winW, g_winH, g_winW * 4);
    sprintf(buf, "shot: nonzero=%d of %d ref=%02X%02X%02X", nonzero, g_winW * g_winH, ref2, ref1, ref0);
    dbg_log(buf);

    DeleteObject(dib);
    DeleteDC(mdc);
    ReleaseDC(NULL, sdc);
    DestroyWindow(g_hwnd);
}

/* 只导出菜单自身的渲染缓冲, 用于检查圆角/文字/高亮 */
static void run_menu_shot(void)
{
    int w;
    int h;
    int i;
    char path[24];
    char buf[96];

    if (!init_gfx()) return;
    g_userScale = 1.0f;        /* 预览固定 100%, 不受用户存档影响 */
    g_skin = 0;
    compute_scale();
    if (!surface_create(&g_pet, g_winW, g_winH)) return;
    for (i = 0; i < SKIN_COUNT; i++) {
        g_skin = i;
        render_scene(now_sec());
        sprintf(path, "pet-skin%d.bmp", i + 1);
        save_bmp32(path, g_pet.bits, g_pet.w, g_pet.h, g_pet.stride);
    }
    g_skin = 0;
    render_scene(now_sec());
    menu_open();
    if (!g_menuWnd || !g_menuSfc.bits) { dbg_log("menushot: no menu surface"); return; }
    w = g_menuSfc.w;
    h = g_menuSfc.h;
    save_bmp32("menu-sheet.bmp", g_menuSfc.bits, w, h, g_menuSfc.stride);
    g_menuHover = 1;
    menu_paint();
    save_bmp32("menu-hover.bmp", g_menuSfc.bits, w, h, g_menuSfc.stride);

    /* 外观页: 直接列出全部皮肤名 + 当前项打勾(先拍"选中第 1 套", 再拍"选中第 4 套") */
    menu_set_page(MENU_PAGE_LOOK);
    w = g_menuSfc.w;
    h = g_menuSfc.h;
    save_bmp32("menu-look.bmp", g_menuSfc.bits, w, h, g_menuSfc.stride);

    /* 再拍一张子列向右展开的(锚点挪到屏幕中部); 贴边左翻的情况已由上图覆盖 */
    g_anchorX = 760;
    g_anchorY = 260;
    menu_relayout();
    w = g_menuSfc.w;
    h = g_menuSfc.h;
    save_bmp32("menu-right.bmp", g_menuSfc.bits, w, h, g_menuSfc.stride);
    g_skin = SKIN_COUNT - 1;
    menu_paint();
    save_bmp32("menu-look2.bmp", g_menuSfc.bits, w, h, g_menuSfc.stride);
    menu_set_page(MENU_PAGE_QUICK);
    w = g_menuSfc.w;
    h = g_menuSfc.h;
    save_bmp32("menu-quick.bmp", g_menuSfc.bits, w, h, g_menuSfc.stride);

    /* 再拍两张: 有自定义项时的快捷页(图标 + 分类入口), 以及点进分类后的子列 */
    /* A 组: 10 条全无分类 -> 快捷页 8 平铺 + 「更多 (2)」, 且子列比主列长(验证向上增长) */
    g_custCount = 0;
    app_add("记事本", "notepad.exe", "");
    app_add("计算器", "calc.exe", "");
    app_add("画图", "mspaint.exe", "");
    app_add("命令提示符", "cmd.exe", "");
    app_add("PowerShell", "powershell.exe", "");
    app_add("资源管理器", "explorer.exe", "");
    app_add("注册表", "regedit.exe", "");
    app_add("任务管理器", "taskmgr.exe", "");
    app_add("写字板", "write.exe", "");
    app_add("字符映射表", "charmap.exe", "");
    grp_build();
    quick_build();
    menu_set_page(MENU_PAGE_QUICK);
    menu_paint();
    w = g_menuSfc.w;
    h = g_menuSfc.h;
    save_bmp32("menu-quick2.bmp", g_menuSfc.bits, w, h, g_menuSfc.stride);
    menu_set_page(MENU_PAGE_CUST0);
    menu_paint();
    w = g_menuSfc.w;
    h = g_menuSfc.h;
    save_bmp32("menu-cat.bmp", g_menuSfc.bits, w, h, g_menuSfc.stride);
    /* 折叠出来的「更多」子页 */
    menu_set_page(MENU_PAGE_MORE);
    menu_paint();
    w = g_menuSfc.w;
    h = g_menuSfc.h;
    save_bmp32("menu-more.bmp", g_menuSfc.bits, w, h, g_menuSfc.stride);

    /* B 组: 带分类的 5 条 -> 快捷页只列分类入口 */
    g_custCount = 0;
    app_add("WPS 文字", "wps.exe", "办公");
    app_add("Excel 表格", "et.exe", "办公");
    app_add("CMD", "cmd.exe", "开发");
    app_add("PowerShell", "powershell.exe", "开发");
    app_add("计算器", "calc.exe", "开发");
    grp_build();
    quick_build();
    menu_set_page(MENU_PAGE_QUICK);
    menu_paint();
    w = g_menuSfc.w;
    h = g_menuSfc.h;
    save_bmp32("menu-quick3.bmp", g_menuSfc.bits, w, h, g_menuSfc.stride);
    g_custCount = 0;

    g_skin = 0;
    sprintf(buf, "menushot: %dx%d scale=%.2f", w, h, g_scale);
    dbg_log(buf);
    ReleaseCapture();
    DestroyWindow(g_menuWnd);
}


/* 多帧渲染: 把待机动画的几个时间点各渲一帧, 用于检查摆臂/呼吸是否真的在动 */
static void run_frameshot(void)
{
    int i;
    double times[8];
    char path[24];

    if (!init_gfx()) return;
    g_userScale = 1.0f;
    g_skin = 0;
    compute_scale();
    if (!surface_create(&g_pet, g_winW, g_winH)) return;
    g_idle = 0;
    g_blinkOn = 0;
    g_nextBlink = 1000.0;

    times[0] = 0.00;
    times[1] = 0.22;
    times[2] = 0.44;
    times[3] = 0.66;
    times[4] = 0.88;
    times[5] = 1.10;
    times[6] = 1.32;
    times[7] = 1.54;

    for (i = 0; i < 8; i++) {
        render_scene(times[i]);
        sprintf(path, "frame-%d.bmp", i + 1);
        save_bmp32(path, g_pet.bits, g_pet.w, g_pet.h, g_pet.stride);
    }

    /* 招手动作的取样帧 */
    g_animKind = 5;
    g_animStart = 0.0;
    times[0] = 0.18;
    times[1] = 0.42;
    times[2] = 0.66;
    times[3] = 0.90;
    times[4] = 1.14;
    times[5] = 1.38;
    times[6] = 1.50;
    times[7] = 1.58;
    for (i = 0; i < 8; i++) {
        render_scene(times[i]);
        sprintf(path, "wave-%d.bmp", i + 1);
        save_bmp32(path, g_pet.bits, g_pet.w, g_pet.h, g_pet.stride);
    }

    /* 空闲微动画的取样帧 */
    g_animKind = 0;
    g_microOn = 1;
    g_microStart = 0.0;
    times[0] = 0.06;
    times[1] = 0.20;
    times[2] = 0.36;
    times[3] = 0.52;
    times[4] = 0.68;
    times[5] = 0.84;
    times[6] = 1.00;
    times[7] = 1.36;
    for (i = 0; i < 8; i++) {
        g_microOn = 1;              /* render_scene 会在末尾把它关掉, 每帧重新打开 */
        g_microStart = 0.0;
        render_scene(times[i]);
        sprintf(path, "micro-%d.bmp", i + 1);
        save_bmp32(path, g_pet.bits, g_pet.w, g_pet.h, g_pet.stride);
    }

    /* 打哈欠的取样帧 */
    g_microOn = 0;
    g_animKind = 6;
    g_animStart = 0.0;
    times[0] = 0.10;
    times[1] = 0.22;
    times[2] = 0.34;
    times[3] = 0.52;
    times[4] = 0.72;
    times[5] = 0.92;
    times[6] = 1.16;
    times[7] = 1.46;
    for (i = 0; i < 8; i++) {
        render_scene(times[i]);
        sprintf(path, "yawn-%d.bmp", i + 1);
        save_bmp32(path, g_pet.bits, g_pet.w, g_pet.h, g_pet.stride);
    }
    /* --- 浮空机(skin 4)的三个新动作: 挥手 / 弹跳 / 思考, 各 4 个时间点 --- */
    g_skin = SKIN_COUNT - 1;
    {
        int k;
        static const int kinds[3] = { 5, 7, 8 };
        static const char *tag[3] = { "fw", "fb", "ft" };
        double ts[4];
        ts[0] = 0.25;
        ts[1] = 0.55;
        ts[2] = 0.85;
        ts[3] = 1.30;
        for (k = 0; k < 3; k++) {
            g_animKind = kinds[k];
            g_animStart = 0.0;
            g_symKind = SYM_NONE;   /* 每段重新开始: 免得上一段的 ! 还在消退期挡住眼睛 */
            g_symOn = 0;
            for (i = 0; i < 4; i++) {
                render_scene(ts[i]);
                sprintf(path, "%s-%d.bmp", tag[k], i + 1);
                save_bmp32(path, g_pet.bits, g_pet.w, g_pet.h, g_pet.stride);
            }
        }
    }
    /* 打盹(z) 与眼神跟随的取样: 各一帧, 用来肉眼确认新动作真的画出来了 */
    g_skin = SKIN_COUNT - 1;
    g_animKind = 0;
    g_doze = 1.0f;
    render_scene(1.0);
    sprintf(path, "doze.bmp");
    save_bmp32(path, g_pet.bits, g_pet.w, g_pet.h, g_pet.stride);
    g_doze = 0.0f;

    g_symKind = SYM_NONE;
    g_symOn = 0;

    g_eyeDx = 6.0f;
    g_eyeDy = -3.2f;
    render_scene(1.0);
    sprintf(path, "look.bmp");
    save_bmp32(path, g_pet.bits, g_pet.w, g_pet.h, g_pet.stride);
    g_eyeDx = 0.0f;
    g_eyeDy = 0.0f;

    g_skin = 0;

    dbg_log("frameshot: done");
}

/* 消息链路自检: 滚轮缩放 / 右键弹菜单 / 菜单命中 */
static void pump_msgs(int loops)
{
    MSG msg;
    int i;

    for (i = 0; i < loops; i++) {
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        Sleep(10);
    }
}

/* --toastshot: 把弹窗单独画一张 BMP 出来看效果, 不依赖真实到点 */
static void run_toastshot(void)
{
    Surface tmp;
    int w;
    int h;
    int pass;

    if (!init_gfx()) return;
    g_userScale = 1.0f;
    compute_scale();
    w = (int)((float)TOAST_W * g_uiScale + 0.5f);
    /* 两遍: 1=短文案(自适应后的最小高度), 2=长文案(看折行和撑高) */
    for (pass = 1; pass <= 2; pass++) {
        toast_set_text(pass == 1 ? S_TOAST_SAMPLE : S_TOAST_SAMPLE2);
        h = (int)(toast_body_h((float)w - 56.0f * g_uiScale) + 90.0f * g_uiScale + 0.5f);
        if (h < (int)((float)TOAST_H * g_uiScale + 0.5f)) h = (int)((float)TOAST_H * g_uiScale + 0.5f);
        if (!surface_create(&tmp, w, h)) return;
        toast_paint_on(&tmp, w, h);
        save_bmp32(pass == 1 ? "toast.bmp" : "toast2.bmp", tmp.bits, w, h, tmp.stride);
        surface_free(&tmp);
    }
    dbg_log("toastshot: done");
}

static void run_diag(void)
{
    WNDCLASSEX wc;
    FILE *f;
    float s0;
    int hx;
    int hy;
    int kind;
    int bub;
    int i;
    RECT mr;
    POINT mp0;
    int vx0;
    int vy0;
    int vw0;
    int vh0;
    char cfgPath[MAX_PATH];
    int rowsBefore;
    int hBefore;
    int restBefore;
    int dragBeforeX;
    int ry;
    int rm;
    int rd;
    int rh2;
    int rmi;
    int rs2;
    int okDate;
    int badDate;
    int okTime;
    int badTime;
    int fired;
    int fired2;
    SYSTEMTIME fake;

    f = fopen("diag.txt", "w");
    if (!f) return;
    fprintf(f, "init_gfx=%d\n", init_gfx());
    g_userScale = 1.0f;        /* 自检固定从 100% 起步, 不受用户存档影响 */
    g_skin = 0;
    compute_scale();
    fprintf(f, "dpi_scale=%.2f scale=%.2f win=%dx%d\n", g_dpiScale, g_scale, g_winW, g_winH);
    if (!surface_create(&g_pet, g_winW, g_winH)) { fprintf(f, "surface: FAIL\n"); fclose(f); return; }
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "ZetaPetWindow";
    RegisterClassEx(&wc);
    g_winX = 400;
    g_winY = 300;
    g_hwnd = CreateWindowEx(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                            "ZetaPetWindow", "ZetaPet", WS_POPUP,
                            g_winX, g_winY, g_winW, g_winH, NULL, NULL, GetModuleHandleA(NULL), NULL);
    if (!g_hwnd) { fprintf(f, "window: FAIL\n"); fclose(f); return; }

    /* 1) 滚轮上行应放大 */
    s0 = g_userScale;
    PostMessage(g_hwnd, WM_MOUSEWHEEL, MAKEWPARAM(0, 120), MAKELPARAM(g_winX + 100, g_winY + 100));
    pump_msgs(20);
    fprintf(f, "wheel_up: user %.2f -> %.2f scale=%.2f win=%dx%d %s\n",
            s0, g_userScale, g_scale, g_winW, g_winH, (g_userScale > s0) ? "OK" : "NO_EFFECT");

    /* 2) 滚轮下行应缩小 */
    s0 = g_userScale;
    PostMessage(g_hwnd, WM_MOUSEWHEEL, MAKEWPARAM(0, (WORD)(-120)), MAKELPARAM(g_winX + 100, g_winY + 100));
    pump_msgs(20);
    fprintf(f, "wheel_down: user %.2f -> %.2f scale=%.2f win=%dx%d %s\n",
            s0, g_userScale, g_scale, g_winW, g_winH, (g_userScale < s0) ? "OK" : "NO_EFFECT");

    /* 3) 右键应弹出菜单 */
    PostMessage(g_hwnd, WM_RBUTTONUP, 0, MAKELPARAM(g_winX + 100, g_winY + 100));
    pump_msgs(20);
    fprintf(f, "rbutton: menu_wnd=%s visible=%s\n",
            g_menuWnd ? "created" : "none",
            (g_menuWnd && IsWindowVisible(g_menuWnd)) ? "yes" : "no");
    if (!g_menuWnd) { fclose(f); return; }

    /* 4) 菜单 hover 命中第 1 项 */
    g_menuHover = -1;
    hx = (int)(30.0f * g_menuScale);
    hy = (int)(24.0f * g_menuScale);
    PostMessage(g_menuWnd, WM_MOUSEMOVE, 0, MAKELPARAM(hx, hy));
    pump_msgs(10);
    fprintf(f, "menu_hover: idx=%d (expect 0) %s\n", g_menuHover, (g_menuHover == 0) ? "OK" : "FAIL");

    /* 5) 点「交互」组应展开子列且菜单不关; 再点心列第一项才触发互动 */
    rowsBefore = sub_rows();
    PostMessage(g_menuWnd, WM_LBUTTONUP, 0, MAKELPARAM(hx, hy));
    pump_msgs(10);
    fprintf(f, "menu_group: page=%d subrows %d->%d side=%d win=%dx%d visible=%s %s\n",
            g_menuPage, rowsBefore, sub_rows(), g_subSide,
            g_menuSfc.w, g_menuSfc.h,
            (g_menuWnd && IsWindowVisible(g_menuWnd)) ? "yes" : "no",
            (g_menuPage == MENU_PAGE_ACT && sub_rows() == 4 &&
             g_menuWnd && IsWindowVisible(g_menuWnd)) ? "OK" : "FAIL");
    /* 5.1) 切子列只许一次 ULW 上屏: 多于一次说明中间那帧旧内容被亮出来过(闪) */
    {
        int c0;
        int c1;

        c0 = g_ulwCount;
        menu_set_sub(MENU_PAGE_SET);
        c1 = g_ulwCount;
        fprintf(f, "menu_noflash: switch_sublist ulw_frames=%d expect=1 %s\n",
                c1 - c0, (c1 - c0 == 1) ? "OK" : "FAIL");
        c0 = g_ulwCount;
        menu_set_sub(MENU_PAGE_REMIND);
        c1 = g_ulwCount;
        fprintf(f, "menu_noflash2: switch_sublist ulw_frames=%d expect=1 %s\n",
                c1 - c0, (c1 - c0 == 1) ? "OK" : "FAIL");
        menu_set_sub(MENU_PAGE_ACT);
    }
    kind = g_animKind;
    bub = g_bubbleOn;
    /* 子列可能翻到左边; 按实际方向算点, 否则会点回主列 */
    hx = (int)((float)((g_subSide == 0) ? (MENU_W + MENU_SUB_GAP + 30) : 30) * g_menuScale);
    PostMessage(g_menuWnd, WM_LBUTTONUP, 0, MAKELPARAM(hx, hy));
    pump_msgs(10);
    fprintf(f, "menu_click: anim %d -> %d bubble %d -> %d menu_visible=%s %s\n",
            kind, g_animKind, bub, g_bubbleOn,
            (g_menuWnd && IsWindowVisible(g_menuWnd)) ? "yes" : "no",
            (g_animKind > 0 && g_bubbleOn) ? "OK" : "FAIL");

    menu_close();

    /* 6) 连续缩小到 25% 下限, 菜单尺寸应保持不变 */
    for (i = 0; i < 22; i++) {
        PostMessage(g_hwnd, WM_MOUSEWHEEL, MAKEWPARAM(0, (WORD)(-120)), MAKELPARAM(g_winX + 10, g_winY + 10));
    }
    pump_msgs(60);
    fprintf(f, "zoom_min: user=%.2f scale=%.2f win=%dx%d menu=%dx%d %s\n",
            g_userScale, g_scale, g_winW, g_winH,
            (int)((float)MENU_W * g_menuScale + 0.5f), (int)((float)menu_height() * g_menuScale + 0.5f),
            (g_userScale <= 0.251f) ? "OK" : "FAIL");
    render_scene(now_sec());
    save_bmp32("pet-min.bmp", g_pet.bits, g_pet.w, g_pet.h, g_pet.stride);

    /* 7) 缩到 25% 后右键: 菜单应仍以鼠标为锚点, 且窗口矩形与预期一致 */
    GetCursorPos(&mp0);
    SetCursorPos(g_winX + g_winW / 2, g_winY + g_winH / 2);
    menu_open();
    if (g_menuWnd) {
        GetWindowRect(g_menuWnd, &mr);
        fprintf(f, "menu_after_zoom: cursor=%d,%d menu_rect=%d,%d,%d,%d expect=%d,%d w=%dx%d %s\n",
                g_winX + g_winW / 2, g_winY + g_winH / 2,
                (int)mr.left, (int)mr.top, (int)mr.right, (int)mr.bottom,
                g_menuX, g_menuY, g_menuSfc.w, g_menuSfc.h,
                (mr.left == g_menuX && mr.top == g_menuY
                 && mr.right - mr.left == g_menuSfc.w
                 && mr.bottom - mr.top == g_menuSfc.h) ? "OK" : "MISALIGNED");
        menu_close();
    }
    SetCursorPos(mp0.x, mp0.y);

    /* 8) 默认右下角位置 + 25% 缩放: 菜单必须落在窗口矩形上、且不越出工作区 */
    g_winX = GetSystemMetrics(SM_CXSCREEN) - g_winW - 48;
    g_winY = GetSystemMetrics(SM_CYSCREEN) - g_winH - 96;
    SetWindowPos(g_hwnd, HWND_TOPMOST, g_winX, g_winY, g_winW, g_winH, SWP_NOACTIVATE);
    SetCursorPos(g_winX + g_winW / 2, g_winY + g_winH / 2);
    GetCursorPos(&mp0);
    menu_open();
    if (g_menuWnd) {
        int inside;
        GetWindowRect(g_menuWnd, &mr);
        inside = work_rect_at(mp0.x, mp0.y, &vx0, &vy0, &vw0, &vh0);
        if (!inside) {
            vx0 = 0; vy0 = 0;
            vw0 = GetSystemMetrics(SM_CXSCREEN);
            vh0 = GetSystemMetrics(SM_CYSCREEN);
        }
        fprintf(f, "menu_corner: cursor=%d,%d rect=%d,%d,%d,%d origin=%d,%d size=%dx%d work=%d,%d,%dx%d %s\n",
                mp0.x, mp0.y, (int)mr.left, (int)mr.top, (int)mr.right, (int)mr.bottom,
                g_menuX, g_menuY, g_menuSfc.w, g_menuSfc.h, vx0, vy0, vw0, vh0,
                ((int)mr.left == g_menuX && (int)mr.top == g_menuY
                 && (int)(mr.right - mr.left) == g_menuSfc.w
                 && (int)(mr.bottom - mr.top) == g_menuSfc.h
                 && (int)mr.left >= vx0 && (int)mr.top >= vy0
                 && (int)mr.right <= vx0 + vw0 && (int)mr.bottom <= vy0 + vh0) ? "OK" : "MISALIGNED");
        menu_close();
    }
    SetCursorPos(mp0.x, mp0.y);

    /* 9) 久坐提醒: 强制触发一次, 应产生动作 + 气泡 */
    g_bubbleOn = 0;
    g_animKind = 0;
    tick_rest(1);
    pump_msgs(10);
    fprintf(f, "rest_reminder: anim=%d bubble=%d count=%d %s\n",
            g_animKind, g_bubbleOn, g_restCount,
            (g_animKind == 2 && g_bubbleOn) ? "OK" : "FAIL");

    /* 10) 配置文件: 在临时路径上做一次存/读往返, 不污染用户真实配置 */
    lstrcpynA(cfgPath, g_cfgPath, MAX_PATH);
    GetCurrentDirectoryA(MAX_PATH - 16, g_cfgPath);
    lstrcatA(g_cfgPath, "\\diag-test.ini");
    g_skin = 2;
    g_userScale = 0.55f;
    g_winX = 111;
    g_winY = 222;
    config_save();
    fprintf(f, "config: saved_to=%s exists=%s\n", g_cfgPath,
            (GetFileAttributesA(g_cfgPath) != INVALID_FILE_ATTRIBUTES) ? "yes" : "no");
    g_skin = 0;
    g_userScale = 1.0f;
    g_winX = 0;
    g_winY = 0;
    g_cfgPosValid = 0;
    config_load();
    fprintf(f, "config_roundtrip: skin=%d scale=%.2f x=%d y=%d %s\n",
            g_skin, g_userScale, g_winX, g_winY,
            (g_skin == 2 && g_userScale > 0.549f && g_userScale < 0.551f
             && g_winX == 111 && g_winY == 222) ? "OK" : "FAIL");
    DeleteFileA(g_cfgPath);
    lstrcpynA(g_cfgPath, cfgPath, MAX_PATH);
    fprintf(f, "config: user_path=%s\n", cfgPath[0] ? cfgPath : "(unset)");

    /* 11) 久坐档位: 关->开 / 30->45->60->90->关 循环 */
    restBefore = g_restMinIdx;
    g_restOn = 1;
    g_restMinIdx = 0;
    run_menu_command(IDM_REST);          /* 30 -> 45 */
    fprintf(f, "rest_tier: idx %d -> %d (%d min) %s\n", 0, g_restMinIdx, REST_MINUTES[g_restMinIdx],
            (g_restMinIdx == 1 && g_restOn) ? "OK" : "FAIL");
    run_menu_command(IDM_REST);          /* 45 -> 60 */
    run_menu_command(IDM_REST);          /* 60 -> 90 */
    run_menu_command(IDM_REST);          /* 90 -> 关 */
    fprintf(f, "rest_tier_off: on=%d idx=%d %s\n", g_restOn, g_restMinIdx,
            (!g_restOn && g_restMinIdx == 1) ? "OK" : "FAIL");
    g_restOn = 1;
    g_restMinIdx = restBefore;

    /* 12) 扩展点: 注册命令后菜单多一行、长高一行, 且能执行 */
    rowsBefore = menu_rows();
    hBefore = menu_height();
    pet_register_cmd(IDM_EXT_BASE, S_EXT_TEST, ext_test_run);
    fprintf(f, "ext_cmd: rows %d->%d height %d->%d %s\n",
            rowsBefore, menu_rows(), hBefore, menu_height(),
            (menu_rows() == rowsBefore + 2 && menu_height() == hBefore + MENU_SEP_H + MENU_ROW_H) ? "OK" : "FAIL");
    run_menu_command(IDM_EXT_BASE);
    fprintf(f, "ext_run: hits=%d %s\n", g_extHits, (g_extHits == 1) ? "OK" : "FAIL");
    menu_open();
    if (g_menuWnd && g_menuSfc.bits) {
        fprintf(f, "ext_menu: surface=%dx%d expect_h=%d %s\n", g_menuSfc.w, g_menuSfc.h,
                (int)((float)menu_height() * g_menuScale + 0.5f),
                (g_menuSfc.h == (int)((float)menu_height() * g_menuScale + 0.5f)) ? "OK" : "FAIL");
        menu_close();
    }

    /* 13) 拖动跟手: 空闲(1fps)时按下并移动, 定时器应立即升频, 窗口不等帧就跟上 */
    g_animKind = 0;
    g_pressOn = 0;
    g_bubbleOn = 0;
    g_blinkOn = 0;
    g_dragging = 0;
    sync_timer();
    fprintf(f, "idle_timer: %dms expect=1000 %s\n", g_timerMs, (g_timerMs == 1000) ? "OK" : "FAIL");
    GetCursorPos(&mp0);
    dragBeforeX = g_winX;
    PostMessage(g_hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(6, 6));
    pump_msgs(6);
    fprintf(f, "drag_timer: %dms expect=16 %s\n", g_timerMs, (g_timerMs == 16) ? "OK" : "FAIL");
    SetCursorPos(g_dragFrom.x + 120, g_dragFrom.y + 80);
    PostMessage(g_hwnd, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(126, 86));
    pump_msgs(6);
    GetWindowRect(g_hwnd, &mr);
    fprintf(f, "drag_follow: x %d -> %d rect=%d,%d %s\n",
            dragBeforeX, g_winX, (int)mr.left, (int)mr.top,
            (g_winX != dragBeforeX && mr.left == g_winX && mr.top == g_winY) ? "OK" : "FAIL");
    PostMessage(g_hwnd, WM_LBUTTONUP, 0, MAKELPARAM(126, 86));
    pump_msgs(6);

    /* 14) 菜单分组: 主菜单短, 子页各自成表 */
    fprintf(f, "menu_pages: main=%d act=%d look=%d remind=%d set=%d %s\n",
            (int)(sizeof(M_MAIN) / sizeof(M_MAIN[0])),
            (int)(sizeof(M_ACT) / sizeof(M_ACT[0])),
            (int)(sizeof(M_LOOK) / sizeof(M_LOOK[0])),
            (int)(sizeof(M_REMIND) / sizeof(M_REMIND[0])),
            (int)(sizeof(M_SET) / sizeof(M_SET[0])),
            ((int)(sizeof(M_MAIN) / sizeof(M_MAIN[0])) <= 10) ? "OK" : "FAIL");

    /* 14c) 自定义快捷 + 分类: 造两条, 验证合并/去重/分类子页 */
    {
        int base_rows;
        int cust_rows;
        int sub_ok;
        char ap[MAX_PATH];
        int grp_n;

        g_custCount = 0;
        app_add("记事本(自定义)", "notepad.exe", "工具");
        app_add("WPS 文字", "wps.exe", "办公");
        grp_build();
        grp_n = g_grpCount;
        quick_build();
        base_rows = g_qcount;
        /* 自定义里已有的 wps 不该在"自动探测"段再出现一遍 */
        {
            int seen = 0;
            int i;
            for (i = 0; i < g_qcount; i++) {
                if (g_qrows[i].cmd == IDM_APP_BASE + 3) seen++;
            }
            cust_rows = seen;
        }
        g_menuPage = MENU_PAGE_CUST0 + 0;
        sub_ok = (page_raw_rows() == g_grp[0].count) ? 1 : 0;
        g_menuPage = MENU_PAGE_MAIN;
        fprintf(f, "apps_page: grp0_cmd=%d -> page=%d %s\n",
                IDM_GRP_CUST_BASE, page_of_group(IDM_GRP_CUST_BASE),
                (page_of_group(IDM_GRP_CUST_BASE) == MENU_PAGE_CUST0) ? "OK" : "FAIL");
        fprintf(f, "apps_probe: cust=%d grp=%d rows=%d sep_wps_dup=%d custpage=%s %s\n",
                g_custCount, grp_n, base_rows, cust_rows,
                sub_ok ? "OK" : "FAIL",
                (base_rows >= 1 && base_rows <= QUICK_MAX) ? "OK" : "FAIL");
        g_custCount = 0;                       /* 自检不留痕 */
    }

    /* 14b) 快捷页探测: 数一数到底判出几种"可新建"和几个"可启动" */
    quick_build();
    fprintf(f, "quick_probe: new=%d app=%d rows=%d txt=%d md=%d word=%d excel=%d wps=%d %s\n",
            g_qnew, g_qapp, g_qcount,
            shellnew_probe(".txt", NULL, 0), shellnew_probe(".md", NULL, 0),
            shellnew_probe(".docx", NULL, 0), shellnew_probe(".xlsx", NULL, 0),
            app_installed("wps.exe"),
            (g_qcount >= 1 && g_qcount <= QUICK_MAX) ? "OK" : "FAIL");
    {
        char ap[MAX_PATH];
        if (app_path_get("winword.exe", ap, MAX_PATH)) {
            fprintf(f, "app_winword: target_is_wps=%d\n", path_has(ap, "kingsoft"));
        }
        if (app_path_get("excel.exe", ap, MAX_PATH)) {
            fprintf(f, "app_excel: target_is_wps=%d\n", path_has(ap, "kingsoft"));
        }
    }
    for (i = 0; i < g_qcount && i < QUICK_MAX; i++) {
        const char *lb = g_qrows[i].label;
        fprintf(f, "quick_row%d: cmd=%d %s\n", i, g_qrows[i].cmd, (lb && lb[0]) ? "has_label" : "separator");
    }

    /* 15) 提醒日期 / 时间解析 */
    ry = 0; rm = 0; rd = 0; rh2 = 0; rmi = 0; rs2 = 0;
    okDate = rem_parse_date("2026-11-13", &ry, &rm, &rd) && ry == 2026 && rm == 11 && rd == 13;
    badDate = rem_parse_date("2026-13-45", &ry, &rm, &rd);
    okTime = rem_parse_time("09:30:00", &rh2, &rmi, &rs2) && rh2 == 9 && rmi == 30 && rs2 == 0;
    badTime = rem_parse_time("25:99", &rh2, &rmi, &rs2);
    fprintf(f, "rem_parse: date=%d/%d time=%d/%d %s\n", okDate, badDate, okTime, badTime,
            (okDate && !badDate && okTime && !badTime) ? "OK" : "FAIL");

    /* 16) 单次提醒到点: 命中一次, 同一秒不重复, 响完自动关 */
    memset(g_rem, 0, sizeof(g_rem));
    memset(&fake, 0, sizeof(fake));
    fake.wYear = 2026;
    fake.wMonth = 11;
    fake.wDay = 13;
    fake.wDayOfWeek = 5;              /* 周五 */
    fake.wHour = 9;
    fake.wMinute = 30;
    fake.wSecond = 0;
    g_rem[0].used = 1;
    g_rem[0].enabled = 1;
    g_rem[0].repeat = REM_REP_ONCE;
    g_rem[0].year = 2026;
    g_rem[0].month = 11;
    g_rem[0].day = 13;
    g_rem[0].hour = 9;
    g_rem[0].minute = 30;
    g_rem[0].second = 0;
    lstrcpynA(g_rem[0].text, S_MENU_REST, REM_TEXT_MAX);
    reminders_recount();
    fired = reminders_check(&fake);
    fired2 = reminders_check(&fake);
    fprintf(f, "rem_fire: fired=%d same_sec=%d enabled=%d %s\n", fired, fired2, g_rem[0].enabled,
            (fired == 1 && fired2 == 0 && g_rem[0].enabled == 0) ? "OK" : "FAIL");

    /* 16b) 区间匹配: 上次检查(09:29:58)之后跳过的秒, 下次检查(09:30:02)补触发 */
    g_rem[0].enabled = 1;
    g_rem[0].repeat = REM_REP_ONCE;
    g_rem[0].firedKey = 0;
    g_lastRemKey = 0;
    reminders_recount();
    {
        SYSTEMTIME before;
        SYSTEMTIME after;
        int missed;
        int caught;
        before = fake;
        before.wMinute = 29;              /* 检查时刻 09:29:58, 在目标秒之前 */
        before.wSecond = 58;
        missed = reminders_check(&before);
        after = fake;
        after.wSecond = 2;                /* 下次检查跳过了目标秒 09:30:00 */
        caught = reminders_check(&after);
        fprintf(f, "rem_window: missed=%d caught=%d %s\n", missed, caught,
                (missed == 0 && caught == 1) ? "OK" : "FAIL");
    }

    /* 17) 每周多选: 选「周一+周三+周五」, 周五该响, 周六不该响 */
    g_rem[0].enabled = 1;
    g_rem[0].repeat = REM_REP_WEEKLY;
    g_rem[0].week = (1 << 0) | (1 << 2) | (1 << 4);   /* 一 / 三 / 五 */
    g_rem[0].firedKey = 0;
    reminders_recount();
    fired = reminders_check(&fake);
    g_rem[0].week = (1 << 5);                          /* 只留周六 */
    g_rem[0].firedKey = 0;
    fired2 = reminders_check(&fake);
    g_rem[0].week = (1 << 0) | (1 << 2) | (1 << 4);   /* 换周一再试 */
    g_rem[0].firedKey = 0;
    {
        SYSTEMTIME mon;
        int fired3;
        int fired4;
        mon = fake;
        mon.wDayOfWeek = 1;                            /* 周一 */
        fired3 = reminders_check(&mon);
        mon.wDayOfWeek = 2;                            /* 周二, 没选 */
        g_rem[0].firedKey = 0;
        fired4 = reminders_check(&mon);
        fprintf(f, "rem_week: fri=%d sat=%d mon=%d tue=%d mask=0x%02X %s\n",
                fired, fired2, fired3, fired4, g_rem[0].week,
                (fired == 1 && fired2 == 0 && fired3 == 1 && fired4 == 0) ? "OK" : "FAIL");
    }
    g_rem[0].week = 5;

    /* 18) 提醒落盘: ini 里应出现 rem0_txt */
    memset(g_rem, 0, sizeof(g_rem));
    g_rem[0].used = 1;
    g_rem[0].enabled = 1;
    g_rem[0].repeat = REM_REP_DAILY;
    g_rem[0].hour = 10;
    g_rem[0].minute = 15;
    g_rem[0].second = 0;
    lstrcpynA(g_rem[0].text, S_REM_SAVED, REM_TEXT_MAX);
    reminders_recount();
    {
        /* 落盘验证走一个临时 ini: 用户存档必须原样不动 */
        char tmpIni[MAX_PATH];
        char got[REM_TEXT_MAX];
        lstrcpynA(tmpIni, g_cfgPath, MAX_PATH);
        lstrcpynA(g_cfgPath, "diag-rem.ini", MAX_PATH);
        DeleteFileA("diag-rem.ini");
        config_save();
        got[0] = 0;
        cfg_get_str("rem0_txt", got, REM_TEXT_MAX);
        fprintf(f, "rem_persist: count=%d txt_ok=%d %s\n", g_remCount, (lstrcmpA(got, S_REM_SAVED) == 0),
                (g_remCount == 1 && lstrcmpA(got, S_REM_SAVED) == 0) ? "OK" : "FAIL");
        DeleteFileA("diag-rem.ini");
        lstrcpynA(g_cfgPath, tmpIni, MAX_PATH);
    }

    /* 19) 菜单里的「定时提醒」应能拉起面板 */
    reminder_panel_open();
    pump_msgs(30);
    {
        RECT pr;
        int needH;
        pr.left = 0;
        pr.top = 0;
        pr.right = 0;
        pr.bottom = 0;
        needH = rem_need_height();
        if (g_remWnd) GetClientRect(g_remWnd, &pr);
        fprintf(f, "rem_panel: wnd=%s size=%dx%d lines=%d need=%d %s\n",
                g_remWnd ? "created" : "none", (int)pr.right, (int)pr.bottom, g_hbRowCount, needH,
                (g_remWnd && pr.right == RS(REM_W) && pr.bottom == needH) ? "OK" : "FAIL");
        if (g_remWnd) DestroyWindow(g_remWnd);
        pump_msgs(10);
    }

    /* 20) 满 6 条时列表不能压到底部提示(用户截图报的就是第 4 条被盖住) */
    {
        RECT pr;
        int i2;
        int needH;
        int ok;
        memset(g_rem, 0, sizeof(g_rem));
        for (i2 = 0; i2 < MAX_REMINDERS; i2++) {
            g_rem[i2].used = 1;
            g_rem[i2].enabled = 1;
            g_rem[i2].repeat = REM_REP_DAILY;
            g_rem[i2].hour = 8 + i2;
            g_rem[i2].minute = 0;
            g_rem[i2].second = 0;
            sprintf(g_rem[i2].text, "row%d", i2 + 1);
        }
        reminders_recount();
        reminder_panel_open();
        pump_msgs(30);
        pr.left = 0;
        pr.top = 0;
        pr.right = 0;
        pr.bottom = 0;
        if (g_remWnd) GetClientRect(g_remWnd, &pr);
        needH = rem_need_height();
        ok = (g_remWnd && g_hbRowCount == MAX_REMINDERS &&
              pr.bottom == needH && pr.bottom >= g_remHintY + RS(16));
        fprintf(f, "rem_rows6: rows=%d client_h=%d hint_y=%d need=%d last_y=%d %s\n",
                g_hbRowCount, (int)pr.bottom, g_remHintY, needH,
                g_hbRowCount ? g_hbRow[g_hbRowCount - 1].y : 0, ok ? "OK" : "FAIL");

        /* 分段选择 + 上下键调值: 只动被选中的那一段, 越界回绕 */
        {
            char tb[32];
            char db[32];
            SetWindowTextA(g_remTimeEdit, "09:30:00");
            SendMessageA(g_remTimeEdit, 0x00B1, 0, 2);      /* 选中「09」时 */
            rem_step_segment(g_remTimeEdit, 2, 1);
            GetWindowTextA(g_remTimeEdit, tb, sizeof(tb));
            SetWindowTextA(g_remDateEdit, "2026-11-13");
            SendMessageA(g_remDateEdit, 0x00B1, 5, 7);      /* 选中月的「11」 */
            rem_step_segment(g_remDateEdit, 1, 1);
            GetWindowTextA(g_remDateEdit, db, sizeof(db));
            fprintf(f, "rem_seg: time=%s date=%s %s\n", tb, db,
                    (lstrcmpA(tb, "10:30:00") == 0 && lstrcmpA(db, "2026-12-13") == 0) ? "OK" : "FAIL");
        }

        /* 「改」: 回填后在原槽上覆盖, 不能变成新增一条 */
        {
            int before;
            int after;
            int slot0;
            char tb[32];
            slot0 = g_hbRowIdx[0];
            before = g_remCount;
            rem_begin_edit(slot0);
            GetWindowTextA(g_remTimeEdit, tb, sizeof(tb));
            SetWindowTextA(g_remTextEdit, "edited");
            rem_save_from_ui();
            after = g_remCount;
            fprintf(f, "rem_edit: slot=%d count %d->%d time=%s text=%s %s\n",
                    slot0, before, after, tb, g_rem[slot0].text,
                    (before == after && g_rem[slot0].used &&
                     lstrcmpA(g_rem[slot0].text, "edited") == 0) ? "OK" : "FAIL");
        }

        if (g_remWnd) DestroyWindow(g_remWnd);
        pump_msgs(10);
    }

    /* 17) 自主行为状态机: 竹蜻蜓到期自动结束; 走位到家转充电; 充完走回归位 */
    {
        double bt = now_sec();
        int k1;

        g_behKind = BEH_COPTER;
        g_behStart = bt - 4.0;              /* 已超过 3.6s: 应自动结束 */
        tick_behavior(bt);
        k1 = g_behKind;

        g_behTx = g_winX;                   /* 目标即当前位置: 一步到位转充电 */
        g_behTy = g_winY;
        g_behKind = BEH_WALKOUT;
        tick_behavior(bt);
        fprintf(f, "beh_state: copter_end=%d arrive_charge=%d %s\n",
                (k1 == BEH_NONE), (g_behKind == BEH_CHARGE),
                (k1 == BEH_NONE && g_behKind == BEH_CHARGE) ? "OK" : "FAIL");

        g_behStart = bt - 9.0;              /* 充电 8s 到期 -> 走回 */
        tick_behavior(bt);
        k1 = g_behKind;
        g_behHomeX = g_winX;
        g_behHomeY = g_winY;
        tick_behavior(bt);
        fprintf(f, "beh_cycle: charge_done=%d back_home=%d %s\n",
                (k1 == BEH_WALKBACK), (g_behKind == BEH_NONE),
                (k1 == BEH_WALKBACK && g_behKind == BEH_NONE) ? "OK" : "FAIL");
        g_behKind = BEH_NONE;
        sync_timer();
    }

    /* 18) 便笺多条: 落盘 -> 回读 -> 删除 -> 回读 */
    {
        HWND w1 = NULL;
        HWND e1 = NULL;
        int note_ok1 = 0;
        int note_ok2 = 0;
        int note_ok3 = 0;

        note_open();
        pump_msgs(10);
        w1 = g_noteWnd;
        e1 = g_noteEdit;
        if (w1 && e1) {
            g_noteCount = 0;
            lstrcpynA(g_notes[0].text, "alpha\nsecond line", NOTE_TEXT_MAX);
            lstrcpynA(g_notes[1].text, "beta", NOTE_TEXT_MAX);
            g_noteCount = 2;
            notes_save();
            {
                FILE *nf = fopen(g_notePath, "rb");
                if (nf) { fclose(nf); note_ok1 = 1; }
            }
            g_noteCount = 0;
            g_notes[0].text[0] = 0;
            g_notes[1].text[0] = 0;
            notes_load();                    /* 回读: 两条都在, 多行文本保真 */
            note_ok2 = (g_noteCount == 2 &&
                        lstrcmpA(g_notes[0].text, "alpha\nsecond line\n") == 0 &&
                        lstrcmpA(g_notes[1].text, "beta\n") == 0);
            notes_del(0);                    /* 删除第一条, 剩 beta */
            notes_save();
            g_noteCount = 0;
            notes_load();
            note_ok3 = (g_noteCount == 1 && lstrcmpA(g_notes[0].text, "beta\n") == 0);
            if (g_noteWnd) DestroyWindow(g_noteWnd);
            pump_msgs(10);
        }
        fprintf(f, "note_panel: wnd=%s edit=%s save=%s roundtrip=%s delete=%s %s\n",
                w1 ? "created" : "FAILED", e1 ? "created" : "FAILED",
                note_ok1 ? "saved" : "MISSING", note_ok2 ? "ok" : "lost",
                note_ok3 ? "ok" : "lost",
                (note_ok1 && note_ok2 && note_ok3) ? "OK" : "FAIL");
    }

    /* 19) 提醒弹窗: 出现在右下角, 等 1.2 秒不许自己消失, 只有点 × 才关 */
    {
        RECT tr;
        int vis1;
        int vis2;
        int vis3;
        int gapR;
        int gapB;

        memset(&tr, 0, sizeof(tr));
        show_reminder_toast("测试提醒: 记得喝水");
        pump_msgs(10);
        vis1 = (g_toastWnd && IsWindowVisible(g_toastWnd)) ? 1 : 0;
        if (g_toastWnd) GetWindowRect(g_toastWnd, &tr);
        get_virtual_rect(&vx0, &vy0, &vw0, &vh0);
        gapR = (vx0 + vw0) - (int)tr.right;
        gapB = (vy0 + vh0) - (int)tr.bottom;
        Sleep(1200);                     /* 故意等一会儿: 自动关闭就会在这期间翻车 */
        pump_msgs(1);
        vis2 = (g_toastWnd && IsWindowVisible(g_toastWnd)) ? 1 : 0;
        PostMessage(g_toastWnd, WM_LBUTTONUP, 0,
                    MAKELPARAM((int)tr.right - (int)tr.left - 20, 18));
        pump_msgs(5);
        vis3 = (g_toastWnd && IsWindowVisible(g_toastWnd)) ? 1 : 0;
        fprintf(f, "toast_popup: shown=%d still_there_after_1.2s=%d close_on_x_click=%d gap_right=%d gap_bottom=%d %s\n",
                vis1, vis2, vis3 ? 1 : 0, gapR, gapB,
                (vis1 && vis2 && vis3 == 0 && gapR > 0 && gapR < 60 && gapB > 0 && gapB < 60) ? "OK" : "FAIL");
    }

    DestroyWindow(g_hwnd);
    fprintf(f, "RESULT=DONE\n");
    fclose(f);
}

/* 自检/截图模式的入口共用: 建宠物主窗口(分层 + 置顶 + 不进任务栏 + 不抢焦点) */
static HWND pet_window_create(int x, int y, int w, int h)
{
    WNDCLASSEX wc;

    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "ZetaPetWindow";
    RegisterClassEx(&wc);        /* 已注册过会失败, 忽略: 同名类照样能建窗口 */
    return CreateWindowEx(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                          "ZetaPetWindow", "ZetaPet", WS_POPUP,
                          x, y, w, h, NULL, NULL, GetModuleHandleA(NULL), NULL);
}

/* 性能自检: 分别量「绘制一帧」和「上传一帧」的平均耗时 */
static void run_bench(void)
{
    FILE *f;
    double t0;
    double t1;
    double rms;
    double pms;
    double dms;
    int i;

    f = fopen("bench.txt", "w");
    if (!f) return;
    if (!init_gfx()) { fprintf(f, "init_gfx: FAIL\n"); fclose(f); return; }
    g_userScale = 1.0f;
    compute_scale();
    if (!surface_create(&g_pet, g_winW, g_winH)) { fprintf(f, "surface: FAIL\n"); fclose(f); return; }
    g_winX = 200;
    g_winY = 200;
    g_hwnd = pet_window_create(g_winX, g_winY, g_winW, g_winH);
    if (!g_hwnd) { fprintf(f, "window: FAIL\n"); fclose(f); return; }

    render_scene(now_sec());
    present();
    t0 = now_sec();
    for (i = 0; i < 60; i++) render_scene(t0 + (double)i * 0.016);
    t1 = now_sec();
    rms = (t1 - t0) * 1000.0 / 60.0;

    t0 = now_sec();
    for (i = 0; i < 60; i++) present();
    t1 = now_sec();
    pms = (t1 - t0) * 1000.0 / 60.0;

    g_partialOn = 1;
    g_partialR.left = 46;
    g_partialR.top = 88;
    g_partialR.right = 194;
    g_partialR.bottom = 168;
    g_partialSkip = 0;
    t0 = now_sec();
    for (i = 0; i < 60; i++) {
        g_partialSkip = 0;              /* 别被"45 帧校正"掺进来 */
        present_tick();
    }
    t1 = now_sec();
    dms = (t1 - t0) * 1000.0 / 60.0;
    g_partialOn = 0;

    fprintf(f, "surface=%dx%d\n", g_winW, g_winH);
    fprintf(f, "render_per_frame=%.2fms present_per_frame=%.2fms total=%.2fms\n", rms, pms, rms + pms);
    fprintf(f, "present_full_bytes=%.0fKB present_dirty_bytes=%.0fKB\n",
            (double)g_winW * g_winH * 4.0 / 1024.0,
            (double)((g_partialR.right - g_partialR.left) * g_scale) *
            (double)((g_partialR.bottom - g_partialR.top) * g_scale) * 4.0 / 1024.0);
    fprintf(f, "present_dirty_per_frame=%.2fms (%.1f%% of full)\n",
            dms, pms > 0.0001 ? 100.0 * dms / pms : 0.0);
    fprintf(f, "fps_of_16ms_budget=%.1f\n", 16.0 / (rms + pms));
    DestroyWindow(g_hwnd);
    fclose(f);
}

/* 抓一张提醒面板的客户区到 32bpp bmp, 返回 PrintWindow 是否成功 */
static int rem_snap(HWND panel, const char *file)
{
    BITMAPINFO bmi;
    void *bits;
    HDC sdc;
    HDC mdc;
    HBITMAP dib;
    HGDIOBJ oldbmp;
    RECT wr;
    int w;
    int h;
    int i;
    BYTE *px;
    BOOL ok;

    GetClientRect(panel, &wr);
    w = wr.right;
    h = wr.bottom;
    if (w <= 0 || h <= 0) return 0;
    sdc = GetDC(panel);
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    bits = NULL;
    dib = CreateDIBSection(sdc, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!dib || !bits) {
        ReleaseDC(panel, sdc);
        return 0;
    }
    mdc = CreateCompatibleDC(sdc);
    oldbmp = SelectObject(mdc, dib);
    {
        typedef BOOL (WINAPI *PFN_PW)(HWND, HDC, UINT);
        PFN_PW pw;
        pw = (PFN_PW)GetProcAddress(GetModuleHandleA("user32.dll"), "PrintWindow");
        ok = pw ? pw(panel, mdc, 0) : FALSE;
        if (!ok) SendMessageW(panel, WM_PRINT, (WPARAM)mdc, PRF_CLIENT | PRF_CHILDREN | PRF_ERASEBKGND);
    }
    SelectObject(mdc, oldbmp);
    DeleteDC(mdc);
    ReleaseDC(panel, sdc);

    px = (BYTE *)bits;                 /* PrintWindow 的 alpha 是 0, 补成不透明再存 */
    for (i = 0; i < w * h; i++) px[i * 4 + 3] = 255;
    save_bmp32(file, bits, w, h, w * 4);
    DeleteObject(dib);
    return (int)ok;
}

/* 快捷管理面板取证: 造几条示例(含两个分类), PrintWindow 抓图 + 写参数 */
static void run_qp_shot(void)
{
    WNDCLASSEX wc;
    FILE *f;
    int ok;
    int i;
    int icons;

    if (!init_gfx()) return;
    g_userScale = 1.0f;
    compute_scale();
    if (!surface_create(&g_pet, g_winW, g_winH)) return;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = g_inst;
    wc.lpszClassName = "ZetaPetWindow";
    RegisterClassEx(&wc);
    g_winX = 300;
    g_winY = 160;
    g_hwnd = CreateWindowEx(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                            "ZetaPetWindow", "ZetaPet", WS_POPUP,
                            g_winX, g_winY, g_winW, g_winH, NULL, NULL, g_inst, NULL);

    g_custCount = 0;
    app_add("WPS 文字", "wps.exe", "办公");
    app_add("记事本", "notepad.exe", "办公");
    app_add("VS Code", "code.exe", "开发");
    app_add("计算器", "calc.exe", "开发");
    app_add("项目目录", "D:\\html5\\deskpet-c", "");
    grp_build();

    quick_panel_open();
    pump_msgs(60);
    if (!g_qpWnd) return;
    ok = rem_snap(g_qpWnd, "quick-panel.bmp");
    f = fopen("qpshot.txt", "w");
    if (f) {
        icons = 0;
        for (i = 0; i < g_custCount; i++) if (g_qpIco[i]) icons++;
        fprintf(f, "panel=%dx%d printwindow=%d rows=%d grp=%d icons=%d/%d\n",
                QS(QP_W), g_qpCurH, ok, g_custCount, g_grpCount, icons, g_custCount);
        fprintf(f, "grp0=%s n0=%d grp1=%s n1=%d\n",
                g_grp[0].name, g_grp[0].count, g_grp[1].name, g_grp[1].count);
        fclose(f);
    }
    DestroyWindow(g_qpWnd);
    dbg_log("qpshot done");
}

/* 交互断言: 每款游戏各点一下, 看状态真的变了 */
static void run_game_test(void)
{
    FILE *f;
    int before;
    int pass;
    int total;
    int rst_moves;
    int t0;
    int t1;

    pass = 0;
    total = 0;
    f = fopen("gametest.txt", "w");

    /* 2048: 四个方向各点一次, 至少一次产生位移 */
    game_open(GAME_2048);
    pump_msgs(6);
    if (g_gWnd) {
        int i;
        before = g_gMoves;
        for (i = 0; i < 4; i++) {
            int ax;
            int ay;
            ax = g_gArrow[i].x + g_gArrow[i].w / 2;
            ay = g_gArrow[i].y + g_gArrow[i].h / 2;
            PostMessage(g_gWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(ax, ay));
            PostMessage(g_gWnd, WM_LBUTTONUP, 0, MAKELPARAM(ax, ay));
            pump_msgs(4);
        }
        if (f) fprintf(f, "g2048_arrow: moves %d->%d %s\n", before, g_gMoves,
                       (g_gMoves > before) ? "OK" : "FAIL");
        if (g_gMoves > before) pass++;
        total++;
        DestroyWindow(g_gWnd);
        pump_msgs(4);
    }

    /* 华容道: 点空格左边那格 */
    game_open(GAME_PUZ);
    pump_msgs(6);
    if (g_gWnd) {
        int i;
        int er;
        int ec;
        int tx;
        int ty;
        er = -1;
        ec = -1;
        for (i = 0; i < 16; i++) if (!g_tile[i]) { er = i / 4; ec = i % 4; }
        before = g_gMoves;
        tx = ec;
        ty = er;
        if (ec > 0) tx = ec - 1;
        else tx = ec + 1;              /* 空格在首列时点它右边那格 */
        tx = g_bx + tx * g_cell + g_cell / 2;
        ty = g_by + ty * g_cell + g_cell / 2;
        if (er >= 0) {
            PostMessage(g_gWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(tx, ty));
            PostMessage(g_gWnd, WM_LBUTTONUP, 0, MAKELPARAM(tx, ty));
            pump_msgs(4);
        }
        if (f) fprintf(f, "gpuz_swap: empty=(%d,%d) moves %d->%d %s\n", er, ec, before, g_gMoves,
                       (g_gMoves > before) ? "OK" : "FAIL");
        if (g_gMoves > before) pass++;
        total++;
        DestroyWindow(g_gWnd);
        pump_msgs(4);
    }

    /* 推箱子: 点玩家旁边任意一个能走的空地 */
    game_open(GAME_SOKO);
    pump_msgs(6);
    if (g_gWnd) {
        int tx;
        int ty;
        int ddr;
        int ddc;
        int nx;
        int ny;
        int found;
        before = g_gMoves;
        tx = g_bx + g_px * g_cell + g_cell / 2;
        ty = g_by + g_py * g_cell + g_cell / 2;
        found = 0;
        for (ddr = -1; ddr <= 1 && !found; ddr++)
            for (ddc = -1; ddc <= 1 && !found; ddc++) {
                if ((!ddr && !ddc) || (ddr && ddc)) continue;
                nx = g_px + ddc;
                ny = g_py + ddr;
                if (nx < 0 || nx >= g_bc || ny < 0 || ny >= g_br) continue;
                if (g_map[ny * g_bc + nx] == 1) continue;
                if (g_box[ny * g_bc + nx]) continue;
                found = 1;
                tx = g_bx + nx * g_cell + g_cell / 2;
                ty = g_by + ny * g_cell + g_cell / 2;
            }
        PostMessage(g_gWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(tx, ty));
        PostMessage(g_gWnd, WM_LBUTTONUP, 0, MAKELPARAM(tx, ty));
        pump_msgs(4);
        if (f) fprintf(f, "gsoko_step: moves %d->%d %s\n", before, g_gMoves,
                       (g_gMoves > before) ? "OK" : "FAIL");
        if (g_gMoves > before) pass++;
        total++;
        DestroyWindow(g_gWnd);
        pump_msgs(4);
    }

    /* 接水管: 点左上角, 旋转一次 */
    game_open(GAME_PIPE);
    pump_msgs(6);
    if (g_gWnd) {
        int tx;
        int ty;
        int rot0;
        int mid;
        before = g_gMoves;
        rot0 = g_pipeRot[1];
        tx = g_bx + g_cell + g_cell / 2;      /* 1 号格: 水源格不许转, 点它旁边那格 */
        ty = g_by + g_cell / 2;
        PostMessage(g_gWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(tx, ty));
        PostMessage(g_gWnd, WM_LBUTTONUP, 0, MAKELPARAM(tx, ty));
        pump_msgs(4);
        mid = g_pipeRot[1];                    /* 动画期间朝向还没变 */
        Sleep(200);                            /* 转动有 140ms 动画, 等它走完 */
        pump_msgs(4);
        if (f) fprintf(f, "gpipe_rot: mid=%d rot %d->%d moves %d->%d %s\n", mid, rot0,
                       g_pipeRot[1], before, g_gMoves,
                       (g_gMoves > before && mid == rot0 && g_pipeRot[1] != rot0) ? "OK" : "FAIL");
        if (g_gMoves > before && mid == rot0 && g_pipeRot[1] != rot0) pass++;
        total++;
        DestroyWindow(g_gWnd);
        pump_msgs(4);
    }

    /* 记忆翻牌: 连点两格, 至少产生一个动作 */
    game_open(GAME_MEMO);
    pump_msgs(6);
    if (g_gWnd) {
        int tx;
        int ty;
        before = g_gMoves;
        tx = g_bx + g_cell / 2;
        ty = g_by + g_cell / 2;
        PostMessage(g_gWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(tx, ty));
        PostMessage(g_gWnd, WM_LBUTTONUP, 0, MAKELPARAM(tx, ty));
        pump_msgs(4);
        tx = g_bx + g_cell + g_cell / 2;
        ty = g_by + g_cell + g_cell / 2;
        PostMessage(g_gWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(tx, ty));
        PostMessage(g_gWnd, WM_LBUTTONUP, 0, MAKELPARAM(tx, ty));
        pump_msgs(4);
        if (f) fprintf(f, "gmemo_flip: moves %d->%d %s\n", before, g_gMoves,
                       (g_gMoves >= before + 2) ? "OK" : "FAIL");
        if (g_gMoves >= before + 2) pass++;
        total++;
        DestroyWindow(g_gWnd);
        pump_msgs(4);
    }

    /* 扫雷: 点正中那一格 */
    game_open(GAME_MINE);
    pump_msgs(6);
    if (g_gWnd) {
        int tx;
        int ty;
        int opened;
        int i;
        before = g_gMoves;
        tx = g_bx + (g_mineC / 2) * g_cell + g_cell / 2;
        ty = g_by + (g_mineR / 2) * g_cell + g_cell / 2;
        PostMessage(g_gWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(tx, ty));
        PostMessage(g_gWnd, WM_LBUTTONUP, 0, MAKELPARAM(tx, ty));
        pump_msgs(4);
        opened = 0;
        for (i = 0; i < g_mineR * g_mineC; i++) if (g_mineUp[i]) opened++;
        if (f) fprintf(f, "gmine_click: moves %d->%d opened=%d first=%d %s\n", before, g_gMoves,
                       opened, g_mineFirst, (g_gMoves > before && opened > 0) ? "OK" : "FAIL");
        if (g_gMoves > before && opened > 0) pass++;
        total++;

        /* 规格: Windows 高级版 16 行 30 列 99 雷 */
        {
            int mines;
            int spec;
            mines = 0;
            for (i = 0; i < g_mineR * g_mineC; i++) if (g_mine[i]) mines++;
            spec = (g_mineR == 16 && g_mineC == 30 && g_mineN == 99 && mines == 99);
            if (f) fprintf(f, "gmine_spec: %dx%d mines=%d/%d %s\n", g_mineR, g_mineC,
                           mines, g_mineN, spec ? "OK" : "FAIL");
            if (spec) pass++;
            total++;
        }

        /* 快翻: 给一个已开数字格周围插满旗, 再模拟左右键同按 */
        {
            int per;
            int dr;
            int dc;
            int nb;
            int nr2;
            int nc2;
            int rr2;
            int cc2;
            int op1;
            int op2;
            int tx2;
            int ty2;
            int ok2;

            ok2 = 0;
            per = -1;
            for (i = 0; i < g_mineR * g_mineC && per < 0; i++) {
                int has;
                if (!g_mineUp[i] || mine_adj(i) == 0) continue;
                rr2 = i / g_mineC;
                cc2 = i % g_mineC;
                has = 0;
                for (dr = -1; dr <= 1 && !has; dr++)
                    for (dc = -1; dc <= 1 && !has; dc++) {
                        if (!dr && !dc) continue;
                        nr2 = rr2 + dr;
                        nc2 = cc2 + dc;
                        if (nr2 < 0 || nr2 >= g_mineR || nc2 < 0 || nc2 >= g_mineC) continue;
                        nb = nr2 * g_mineC + nc2;
                        if (!g_mineUp[nb] && !g_mineFlag[nb]) has = 1;
                    }
                if (has) per = i;
            }
            if (per >= 0) {
                int left;
                left = 0;
                rr2 = per / g_mineC;
                cc2 = per % g_mineC;
                for (dr = -1; dr <= 1; dr++)
                    for (dc = -1; dc <= 1; dc++) {
                        if (!dr && !dc) continue;
                        nr2 = rr2 + dr;
                        nc2 = cc2 + dc;
                        if (nr2 < 0 || nr2 >= g_mineR || nc2 < 0 || nc2 >= g_mineC) continue;
                        nb = nr2 * g_mineC + nc2;
                        if (g_mine[nb]) g_mineFlag[nb] = 1;
                        else if (!g_mineUp[nb]) left++;
                    }
                op1 = 0;
                for (i = 0; i < g_mineR * g_mineC; i++) if (g_mineUp[i]) op1++;
                if (left > 0) {
                    tx2 = g_bx + cc2 * g_cell + g_cell / 2;
                    ty2 = g_by + rr2 * g_cell + g_cell / 2;
                    PostMessage(g_gWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(tx2, ty2));
                    PostMessage(g_gWnd, WM_RBUTTONDOWN, MK_LBUTTON | MK_RBUTTON,
                                MAKELPARAM(tx2, ty2));
                    pump_msgs(4);
                    op2 = 0;
                    for (i = 0; i < g_mineR * g_mineC; i++) if (g_mineUp[i]) op2++;
                    /* 快翻那个键的抬起不该再插旗或再翻格 */
                    PostMessage(g_gWnd, WM_LBUTTONUP, 0, MAKELPARAM(tx2, ty2));
                    PostMessage(g_gWnd, WM_RBUTTONUP, 0, MAKELPARAM(tx2, ty2));
                    pump_msgs(4);
                    ok2 = (op2 > op1 && g_mineChordHold == 0);
                } else {
                    ok2 = 1;      /* 这一盘刚好没留下可快翻的格, 不算失败 */
                }
                if (f) fprintf(f, "gmine_chord: opened %d->%d left=%d %s\n", op1, op2, left,
                               (left > 0) ? (ok2 ? "OK" : "FAIL") : "OK(skip)");
                if (ok2) pass++;
                total++;
            }
        }

        DestroyWindow(g_gWnd);
        pump_msgs(4);
    }

    /* 关卡数量与盘面数据 */
    {
        int i;
        int k;
        int boxes;
        int goals;
        int okall;

        okall = 1;
        for (i = 0; i < SOKO_LV_COUNT; i++) {
            soko_new(i);
            boxes = 0;
            goals = 0;
            for (k = 0; k < g_br * g_bc; k++) {
                if (g_box[k]) boxes++;
                if (g_map[k] == 2) goals++;
            }
            if (!boxes || boxes != goals || soko_solved()) okall = 0;
        }
        if (f) fprintf(f, "gsoko_lv: levels=%d boxes=goals %s\n", SOKO_LV_COUNT,
                       okall ? "OK" : "FAIL");
        if (okall) pass++;
        total++;

        okall = 1;
        for (i = 0; i < PIPE_COUNT; i++) {
            int n;
            int wet0;
            int wet1;
            int ii;
            pipe_new(i);
            n = g_br * g_bc;
            if (g_br < 6 || g_br > 10 || g_br != g_bc) okall = 0;
            wet0 = pipe_flow();
            if (wet0 < 2 || wet0 >= n) okall = 0;
            for (ii = 0; ii < n; ii++) g_pipeRot[ii] = 0;
            wet1 = pipe_flow();
            if (wet1 != n) okall = 0;
            if (f) fprintf(f, "gpipe_lv%d: %dx%d init=%d/%d rot0_all=%d\n", i + 1,
                           g_br, g_bc, wet0, n, wet1);
        }
        if (f) fprintf(f, "gpipe_lv: solvable=%s\n", okall ? "OK" : "FAIL");
        if (okall) pass++;
        total++;
    }

    /* 俄罗斯方块: 出块 / 转四圈回原形 / 落到盘底不越界 / 满行必消 */
    {
        int ok;
        int i;
        int j;
        int t0;
        int r0;

        ok = 1;
        tet_new();
        if (g_tetType < 0 || g_tetType >= TET_PN) ok = 0;
        if (g_tetNext < 0 || g_tetNext >= TET_PN) ok = 0;
        if (g_tetLv != 1 || g_tetLines != 0) ok = 0;
        t0 = g_tetType;
        r0 = g_tetRot;
        tet_rot(); tet_rot(); tet_rot(); tet_rot();
        if (g_tetRot != r0) ok = 0;
        if (!tet_fit(t0, 0, 3, 0)) ok = 0;
        for (i = 0; i < 60 && !g_tetOver; i++) tet_down();
        for (i = 0; i < TET_H; i++)
            for (j = 0; j < TET_W; j++)
                if (g_tetB[i][j] > TET_PN) ok = 0;
        /* 盘面填满后出块必须判负 */
        for (i = 0; i < TET_H; i++)
            for (j = 0; j < TET_W; j++) g_tetB[i][j] = 1;
        g_tetOver = 0;
        tet_spawn();
        if (!g_tetOver) ok = 0;
        tet_new();
        for (i = 0; i < TET_W; i++) g_tetB[TET_H - 1][i] = 5;
        if (tet_lock() != 1) ok = 0;
        for (i = 0; i < TET_W; i++) if (g_tetB[TET_H - 1][i]) ok = 0;
        for (i = 0; i < 4; i++) if (TET_SH[0][i][0][0] < 0) ok = 0;
        if (f) fprintf(f, "gtet: spawn/rot4/land/clear1 %s\n", ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;
    }

    /* 连连看: 每关填满且必然有解 / 直连·被挡·拐弯三种判定 */
    {
        int ok;
        int i;
        int j;
        int n;

        ok = 1;
        for (i = 0; i < LK_LV_COUNT; i++) {
            lk_new(i);
            n = 0;
            for (j = 0; j < LK_H * LK_W; j++) if (g_lk[j / LK_W][j % LK_W]) n++;
            if (n != LK_R * LK_C) ok = 0;
            if (g_lkLeft != LK_R * LK_C / 2) ok = 0;
            if (!lk_any()) ok = 0;
        }
        lk_new(0);
        for (i = 0; i < LK_H; i++)
            for (j = 0; j < LK_W; j++) g_lk[i][j] = 0;
        g_lk[1][1] = 1;
        g_lk[1][5] = 1;                    /* 同行直连 */
        if (!lk_ok(1, 1, 1, 5)) { ok = 0; if (f) fprintf(f, "glink_a: line FAIL\n"); }
        /* 同排挡住了还能从外圈绕, 所以这里只测直连和两拐 */
        g_lk[1][1] = 0; g_lk[1][5] = 0;
        g_lk[3][1] = 1; g_lk[3][5] = 1;    /* 同排全挡, 下排也封死, 只能上绕两拐 */
        g_lk[3][2] = 1; g_lk[3][3] = 1; g_lk[3][4] = 1;
        g_lk[4][1] = 1; g_lk[4][2] = 1; g_lk[4][3] = 1; g_lk[4][4] = 1; g_lk[4][5] = 1;
        if (!lk_ok(3, 1, 3, 5)) { ok = 0; if (f) fprintf(f, "glink_c: two-corner FAIL\n"); }
        if (!lk_path(3, 1, 3, 5) || g_lkNp != 4) { ok = 0; if (f) fprintf(f, "glink_p: path pts FAIL\n"); }
        /* 两次点击: 同样的消掉, 不一样只换选中 */
        lk_new(0);
        for (i = 0; i < LK_H; i++)
            for (j = 0; j < LK_W; j++) g_lk[i][j] = 0;
        g_lk[1][1] = 3; g_lk[1][6] = 3;
        g_lkLeft = 1;
        lk_click(0, 0);
        if (g_lkSel < 0) ok = 0;
        lk_click(0, 5);
        if (g_lk[1][1] || g_lk[1][6]) ok = 0;
        if (g_lkLeft != 0) ok = 0;
        if (g_lkNp != 2) { ok = 0; if (f) fprintf(f, "glink_p: straight pts FAIL\n"); }
        if (g_lkFxT != 8 || g_lkFxT1 != 3) { ok = 0; if (f) fprintf(f, "glink_p: fx not armed FAIL\n"); }
        g_lk[2][1] = 1; g_lk[2][2] = 2;
        g_lkLeft = 1;
        lk_click(1, 0);
        lk_click(1, 1);
        if (!g_lk[2][1] || !g_lk[2][2]) ok = 0;     /* 不同图案不该消 */
        if (f) fprintf(f, "glink: fill/solvable/path %s\n", ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;
    }

    /* 下一关按钮 */
    game_open(GAME_PIPE);
    pump_msgs(6);
    if (g_gWnd) {
        int lv0;
        int ok;
        lv0 = g_pipeLv;
        ok = 0;
        if (g_gNext.w > 0) {
            SendMessageW(g_gWnd, WM_LBUTTONDOWN, MK_LBUTTON,
                         MAKELPARAM(g_gNext.x + g_gNext.w / 2, g_gNext.y + g_gNext.h / 2));
            SendMessageW(g_gWnd, WM_LBUTTONUP, 0,
                         MAKELPARAM(g_gNext.x + g_gNext.w / 2, g_gNext.y + g_gNext.h / 2));
            pump_msgs(6);
            ok = (g_pipeLv == lv0 + 1 && !g_gWin && g_gMoves == 0);
        }
        if (f) fprintf(f, "gnext: lv %d->%d win=%d moves=%d nextW=%d %s\n", lv0, g_pipeLv,
                       g_gWin, g_gMoves, g_gNext.w, ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;
        DestroyWindow(g_gWnd);
        pump_msgs(4);
    }
    /* 最后一关不该再出现"下一关" */
    pipe_new(PIPE_COUNT - 1);
    game_layout();
    if (f) fprintf(f, "gnext_last: lv=%d nextW=%d %s\n", g_pipeLv + 1, g_gNext.w,
                   (g_gNext.w == 0) ? "OK" : "FAIL");
    if (g_gNext.w == 0) pass++;
    total++;


    /* 宝石三消: 一步真消 */
    mt_new(0);
    {
        int a;
        int b;
        int s0;
        int ok;
        a = -1;
        b = -1;
        ok = mt_find_move(&a, &b);
        s0 = g_gScore;
        if (ok) mt_do(a, b);
        ok = ok && g_gScore > s0 && g_gMoves == 1 && g_mtAnimT > 0 && mt_find_marks() == 0;
        if (f) fprintf(f, "gmatch: a=%d b=%d score %d->%d moves=%d animT=%d clean=%d %s\n",
                       a, b, s0, g_gScore, g_gMoves, g_mtAnimT, mt_find_marks(),
                       ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;
    }

    /* 4 连出炸弹 / 5 连出闪电 */
    {
        int k;
        int c2;
        int cnt1;
        int ok;
        mt_new(0);
        for (c2 = 0; c2 < MT_N; c2++)
            g_mt[4 * MT_N + c2] = (unsigned char)((c2 < 4) ? 2 : (3 + c2 - 4));
        for (k = 0; k < MT_K; k++) g_mtPow[k] = 0;
        mt_find_marks();
        mt_pick_pow();
        cnt1 = 0;
        for (k = 0; k < MT_K; k++)
            if (g_mtPow[k] == 1 || g_mtPow[k] == 3 || g_mtPow[k] == 4) cnt1++;
        ok = (cnt1 >= 1);                     /* 4 连至少出炸弹, 交叉会升级成火焰/彩虹 */
        if (f) fprintf(f, "gmt_bomb: 4-run bombs=%d %s\n", cnt1, ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;

        mt_new(0);
        for (c2 = 0; c2 < MT_N; c2++)
            g_mt[4 * MT_N + c2] = (unsigned char)((c2 < 5) ? 2 : (3 + c2 - 5));
        for (k = 0; k < MT_K; k++) g_mtPow[k] = 0;
        mt_find_marks();
        mt_pick_pow();
        cnt1 = 0;
        for (k = 0; k < MT_K; k++)
            if (g_mtPow[k] == 2 || g_mtPow[k] == 4) cnt1++;
        ok = (cnt1 >= 1);                     /* 5 连至少出闪电, 叠交叉会升级成彩虹 */
        if (f) fprintf(f, "gmt_bolt: 5-run bolts=%d %s\n", cnt1, ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;
    }

    /* 七图腾: 红火焰一条轴 / 蓝守卫 5x5 / 两枚挨着互触 */
    {
        int k;
        int cnt1;
        int ok;
        mt_new(0);
        for (k = 0; k < MT_K; k++) { g_mtMark[k] = 0; g_mtPow[k] = 0; }
        g_mtMark[27] = 1;
        g_mtPow[27] = 1;
        mt_explode();
        cnt1 = 0;
        for (k = 0; k < MT_K; k++) if (g_mtMark[k]) cnt1++;
        ok = (cnt1 >= 7 && cnt1 <= 9);
        if (f) fprintf(f, "gmt_flame: cells=%d %s\n", cnt1, ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;

        for (k = 0; k < MT_K; k++) { g_mtMark[k] = 0; g_mtPow[k] = 0; }
        g_mtMark[27] = 1;
        g_mtPow[27] = 4;
        mt_explode();
        cnt1 = 0;
        for (k = 0; k < MT_K; k++) if (g_mtMark[k]) cnt1++;
        ok = (cnt1 == 25);
        if (f) fprintf(f, "gmt_guard: cells=%d %s\n", cnt1, ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;

        for (k = 0; k < MT_K; k++) { g_mtMark[k] = 0; g_mtPow[k] = 0; }
        g_mtMark[27] = 1;
        g_mtPow[27] = 4;
        g_mtPow[28] = 4;
        mt_explode();
        cnt1 = 0;
        for (k = 0; k < MT_K; k++) if (g_mtMark[k]) cnt1++;
        ok = (cnt1 == 30 && g_mtPow[28] == 0);
        if (f) fprintf(f, "gmt_chain2: cells=%d left=%d %s\n", cnt1, g_mtPow[28],
                       ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;
    }

    /* 收满目标色就过关 + 步数用尽 */
    {
        int a;
        int b;
        int ok;
        mt_new(0);
        g_mtGot[g_mtTarget - 1] = g_mtNeed;
        ok = mt_find_move(&a, &b);
        if (ok) mt_do(a, b);
        ok = ok && g_gWin == 1;
        if (f) fprintf(f, "gmt_goal: win=%d got=%d/%d %s\n", g_gWin,
                       g_mtGot[g_mtTarget - 1], g_mtNeed, ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;

        mt_new(0);
        g_mtNeed = 999;                        /* 排掉'顺手通关'的干扰 */
        g_gMoves = g_mtMaxMoves + 5;           /* 再撞上时钟减 3 也还在上限之上 */
        ok = mt_find_move(&a, &b);
        if (ok) mt_do(a, b);
        ok = ok && g_mtOver == 1 && g_gWin == 0;
        if (f) fprintf(f, "gmt_runout: over=%d moves=%d/%d %s\n", g_mtOver, g_gMoves,
                       g_mtMaxMoves, ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;
    }

    /* 交叉出火焰 / 交叉叠长边出彩虹 */
    {
        int k;
        int c2;
        int cnt1;
        int ok;
        mt_new(0);
        for (k = 0; k < MT_K; k++) { g_mtMark[k] = 0; g_mtPow[k] = 0; }
        g_mtFxn = 0;
        for (c2 = 3; c2 <= 5; c2++) g_mt[4 * MT_N + c2] = 2;
        g_mt[3 * MT_N + 4] = 2;
        g_mt[5 * MT_N + 4] = 2;
        mt_find_marks();
        mt_pick_pow();
        cnt1 = 0;
        for (k = 0; k < MT_K; k++)
            if (g_mtPow[k] == 3 || g_mtPow[k] == 4) cnt1++;
        ok = (cnt1 >= 1);           /* 交叉出火焰, 长边凑够 5 会升级成彩虹 */
        if (f) fprintf(f, "gmt_fire: L-cross flames=%d %s\n", cnt1, ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;

        mt_new(0);
        for (k = 0; k < MT_K; k++) { g_mtMark[k] = 0; g_mtPow[k] = 0; }
        g_mtFxn = 0;
        for (c2 = 0; c2 <= 4; c2++) g_mt[4 * MT_N + c2] = 2;   /* 横 5 连 */
        g_mt[2 * MT_N + 2] = 2;
        g_mt[3 * MT_N + 2] = 2;                                  /* 竖 3 连 */
        mt_find_marks();
        mt_pick_pow();
        cnt1 = 0;
        for (k = 0; k < MT_K; k++) if (g_mtPow[k] == 4) cnt1++;
        ok = (cnt1 >= 1);
        if (f) fprintf(f, "gmt_rain: cross+5 rainbow=%d %s\n", cnt1, ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;
    }

    /* 绿同色全收 / 橙时间 / 黄财富 / 紫礼物 / 白变色 */
    {
        int k;
        int cnt1;
        int cnt2;
        int col2;
        int s0;
        int ok;
        mt_new(0);
        for (k = 0; k < MT_K; k++) { g_mtMark[k] = 0; g_mtPow[k] = 0; }
        g_mtFxn = 0;
        g_mtMark[27] = 1;
        g_mtPow[27] = 3;
        col2 = g_mt[27];
        cnt2 = 0;
        for (k = 0; k < MT_K; k++) if (g_mt[k] == col2) cnt2++;
        mt_explode();
        cnt1 = 0;
        for (k = 0; k < MT_K; k++) if (g_mtMark[k]) cnt1++;
        ok = (cnt1 == cnt2 && g_mtFxn > 0);
        if (f) fprintf(f, "gmt_harvest: cells=%d same=%d %s\n", cnt1, cnt2,
                       ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;

        mt_new(0);
        for (k = 0; k < MT_K; k++) { g_mtMark[k] = 0; g_mtPow[k] = 0; }
        g_mtFxn = 0;
        g_gMoves = 10;
        g_mtMark[27] = 1;
        g_mtPow[27] = 6;
        mt_explode();
        ok = (g_gMoves == 7 && g_mtFxn > 0);
        if (f) fprintf(f, "gmt_clock: moves 10->%d fx=%d %s\n", g_gMoves, g_mtFxn,
                       ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;

        mt_new(0);
        for (k = 0; k < MT_K; k++) { g_mtMark[k] = 0; g_mtPow[k] = 0; }
        g_mtFxn = 0;
        s0 = g_gScore;
        g_mtMark[27] = 1;
        g_mtPow[27] = 7;
        mt_explode();
        ok = (g_gScore - s0 == 800 && g_mtFxn > 0);
        if (f) fprintf(f, "gmt_wealth: +%d %s\n", g_gScore - s0, ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;

        mt_new(0);
        for (k = 0; k < MT_K; k++) { g_mtMark[k] = 0; g_mtPow[k] = 0; }
        g_mtFxn = 0;
        g_mtMark[27] = 1;
        g_mtPow[27] = 5;
        mt_explode();
        cnt1 = 0;
        for (k = 0; k < MT_K; k++) if (g_mtPow[k]) cnt1++;
        ok = (cnt1 == 2 && g_mtFxn > 0);
        if (f) fprintf(f, "gmt_gift: gifts=%d %s\n", cnt1, ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;

        mt_new(0);
        for (k = 0; k < MT_K; k++) { g_mtMark[k] = 0; g_mtPow[k] = 0; }
        g_mtFxn = 0;
        g_mtMark[27] = 1;
        g_mtPow[27] = 2;
        col2 = g_mt[27];
        cnt2 = 0;
        for (k = 0; k < MT_K; k++) if (g_mt[k] == col2) cnt2++;
        mt_explode();
        cnt1 = 0;
        for (k = 0; k < MT_K; k++) if (g_mt[k] == col2) cnt1++;
        ok = (cnt1 >= cnt2 + 3 && g_mtFxn > 0);
        if (f) fprintf(f, "gmt_recolor: %d->%d %s\n", cnt2, cnt1, ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;
    }

    /* 拖动换位: 按下 → 拖过阈值 → 抬起, 不该再走点击 */
    game_open(GAME_MATCH);
    pump_msgs(6);
    if (g_gWnd) {
        int a;
        int b;
        int ok;
        int ar;
        int ac;
        int br;
        int bc;
        int px;
        int py;
        a = -1;
        b = -1;
        ok = 0;
        if (mt_find_move(&a, &b)) {
            ar = a / MT_N;
            ac = a % MT_N;
            br = b / MT_N;
            bc = b % MT_N;
            px = g_bx + ac * g_cell + g_cell / 2;
            py = g_by + ar * g_cell + g_cell / 2;
            SendMessageW(g_gWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(px, py));
            SendMessageW(g_gWnd, WM_MOUSEMOVE, MK_LBUTTON,
                         MAKELPARAM(px + (bc - ac) * g_cell, py + (br - ar) * g_cell));
            SendMessageW(g_gWnd, WM_LBUTTONUP, 0,
                         MAKELPARAM(px + (bc - ac) * g_cell, py + (br - ar) * g_cell));
            mt_commit();                       /* 等价于 90ms 滑到位 */
            pump_msgs(4);
            ok = (g_gMoves == 1 && g_gScore > 0);
        }
        if (f) fprintf(f, "gmt_drag: a=%d b=%d moves=%d score=%d %s
", a, b, g_gMoves,
                       g_gScore, ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;
        DestroyWindow(g_gWnd);
        pump_msgs(4);
    }

    /* 8 关可行性试跑(只打印, 不进 pass/total) */
    {
        int lv;
        int t;
        int won;
        int over;
        int lose;
        for (lv = 0; lv < MT_LV_COUNT; lv++) {
            won = 0;
            over = 0;
            lose = 0;
            for (t = 0; t < 10; t++) {
                int step;
                int a2;
                int b2;
                mt_new(lv);
                for (step = 0; step < MT_LV[lv].moves + 6; step++) {
                    if (g_gWin || g_mtOver) break;
                    if (!mt_find_move(&a2, &b2)) break;
                    mt_do(a2, b2);
                }
                if (g_gWin) won++;
                else if (g_mtOver) over++;
                else lose++;
            }
            if (f) fprintf(f, "gmt_lv%d: need=%d moves=%d won=%d/10 over=%d stuck=%d\n",
                           lv + 1, MT_LV[lv].need, MT_LV[lv].moves, won, over, lose);
        }
    }

    /* 方向键 */
    game_open(GAME_SOKO);
    pump_msgs(6);
    if (g_gWnd) {
        before = g_gMoves;
        SendMessageW(g_gWnd, WM_KEYDOWN, VK_DOWN, 0);
        pump_msgs(4);
        if (f) fprintf(f, "gkey_soko: moves %d->%d %s\n", before, g_gMoves,
                       (g_gMoves > before) ? "OK" : "FAIL");
        if (g_gMoves > before) pass++;
        total++;
        DestroyWindow(g_gWnd);
        pump_msgs(4);
    }
    game_open(GAME_2048);
    pump_msgs(6);
    if (g_gWnd) {
        before = g_gMoves;
        SendMessageW(g_gWnd, WM_KEYDOWN, VK_LEFT, 0);
        SendMessageW(g_gWnd, WM_KEYDOWN, VK_UP, 0);
        SendMessageW(g_gWnd, WM_KEYDOWN, VK_RIGHT, 0);
        pump_msgs(4);
        if (f) fprintf(f, "gkey_2048: moves %d->%d %s\n", before, g_gMoves,
                       (g_gMoves > before) ? "OK" : "FAIL");
        if (g_gMoves > before) pass++;
        total++;
        DestroyWindow(g_gWnd);
        pump_msgs(4);
    }

    /* 成绩: 规则 / 落盘往返 / 只记一次 */
    {
        char keep[MAX_PATH];
        int ok;

        lstrcpynA(keep, g_cfgPath, MAX_PATH);
        GetCurrentDirectoryA(MAX_PATH - 16, g_cfgPath);
        lstrcatA(g_cfgPath, "\\diag-rec.ini");
        memset(g_recScore, 0, sizeof(g_recScore));
        memset(g_recMoves, 0, sizeof(g_recMoves));
        memset(g_recTime, 0, sizeof(g_recTime));
        g_newRec = 0;
        rec_maybe(GAME_TETRIS, 1, 500, 0, 0, 0, 0);
        rec_maybe(GAME_TETRIS, 1, 400, 0, 0, 0, 0);        /* 低分不覆盖 */
        rec_maybe(GAME_TETRIS, 1, 800, 1, 42, 1, 95);
        rec_maybe(GAME_SOKO, 0, 0, 1, 30, 1, 60);
        ok = (g_recScore[GAME_TETRIS] == 800 && g_recMoves[GAME_TETRIS] == 42
              && g_recTime[GAME_TETRIS] == 95 && g_recMoves[GAME_SOKO] == 30
              && g_recScore[GAME_SOKO] == 0);
        if (f) fprintf(f, "rec_rules: tetris=%d/%d/%d soko=%d/%d %s\n",
                       g_recScore[GAME_TETRIS], g_recMoves[GAME_TETRIS],
                       g_recTime[GAME_TETRIS], g_recMoves[GAME_SOKO],
                       g_recTime[GAME_SOKO], ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;

        config_save();
        memset(g_recScore, 0, sizeof(g_recScore));
        memset(g_recMoves, 0, sizeof(g_recMoves));
        memset(g_recTime, 0, sizeof(g_recTime));
        config_load();
        ok = (g_recScore[GAME_TETRIS] == 800 && g_recMoves[GAME_TETRIS] == 42
              && g_recTime[GAME_TETRIS] == 95 && g_recMoves[GAME_SOKO] == 30);
        if (f) fprintf(f, "rec_persist: tetris=%d/%d/%d soko=%d/%d %s\n",
                       g_recScore[GAME_TETRIS], g_recMoves[GAME_TETRIS],
                       g_recTime[GAME_TETRIS], g_recMoves[GAME_SOKO],
                       g_recTime[GAME_SOKO], ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;

        /* rec_check 每局只结一次账 */
        g_diagMode = 0;
        g_gameKind = GAME_TETRIS;
        g_tetOver = 1;
        g_gScore = 1234;
        g_gMoves = 77;
        g_recDone = 0;
        rec_check();
        rec_check();
        ok = (g_recScore[GAME_TETRIS] == 1234 && g_recDone == 1);
        if (f) fprintf(f, "rec_once: score=%d done=%d %s\n",
                       g_recScore[GAME_TETRIS], g_recDone, ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;
        /* 实时分数: 脏标记 -> rec_flush 落盘 */
        g_recScore[GAME_2048] = 4321;
        g_recDirty = 1;
        rec_flush();
        g_recScore[GAME_2048] = 0;
        config_load();
        ok = (g_recScore[GAME_2048] == 4321);
        if (f) fprintf(f, "rec_flush: saved=%d %s\n", g_recScore[GAME_2048],
                       ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;

        g_tetOver = 0;
        g_diagMode = 1;
        g_recDirty = 0;
        DeleteFileA(g_cfgPath);
        lstrcpynA(g_cfgPath, keep, MAX_PATH);
        memset(g_recScore, 0, sizeof(g_recScore));
        memset(g_recMoves, 0, sizeof(g_recMoves));
        memset(g_recTime, 0, sizeof(g_recTime));
    }

    /* 三消无限模式: 第 9 个槽, 无目标色 / 不限步 */
    {
        int lvc;
        int ok;
        g_gameKind = GAME_MATCH;
        g_mtLv = MT_INF;
        mt_new(MT_INF);
        lvc = game_lv_count();
        ok = (g_mtLv == MT_INF && g_mtTarget == 0 && g_mtNeed == 0
              && g_mtMaxMoves == 0 && lvc == MT_LV_COUNT + 1);
        if (f) fprintf(f, "mt_infinite: lv=%d target=%d maxmoves=%d lvc=%d %s\n",
                       g_mtLv, g_mtTarget, g_mtMaxMoves, lvc, ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;
    }

    /* 2048 撤销: 一步可撤, 撤完再撤无效 */
    {
        unsigned char tb[16];
        int i;
        int j;
        int ok;
        int any;
        game_open(GAME_2048);
        pump_msgs(6);
        ok = 0;
        if (g_gWnd) {
            any = 0;
            for (i = 0; i < 4 && !any; i++) {
                for (j = 0; j < 16; j++) tb[j] = g_b2[j];
                SendMessageW(g_gWnd, WM_KEYDOWN, VK_LEFT, 0);
                pump_msgs(4);
                if (g_gMoves > 0) any = 1;
            }
            ok = any;
            if (ok) {
                g2048_undo();
                for (j = 0; j < 16; j++) if (tb[j] != g_b2[j]) ok = 0;
                if (g_gMoves != 0) ok = 0;
                g2048_undo();                  /* 第二次应该什么都不动 */
                for (j = 0; j < 16; j++) if (tb[j] != g_b2[j]) ok = 0;
            }
            if (f) fprintf(f, "undo_2048: any_move=%d restored=%d moves=%d %s\n",
                           any, ok, g_gMoves, ok ? "OK" : "FAIL");
            if (ok) pass++;
            total++;
            DestroyWindow(g_gWnd);
            pump_msgs(4);
        }
    }

    /* 挪车: 21 关解析 + 车不重叠 + 首关真能全清 */
    {
        int lv;
        int bad;
        int ok;
        int steps;
        int guard;
        bad = 0;
        for (lv = 0; lv < RUSH_LV_COUNT; lv++) {
            int i;
            rush_new(lv);
            if (g_ruN < 9) bad++;
            for (i = 0; i < g_ruN; i++) {
                int k;
                int r;
                int c;
                for (k = 0; k < g_ruCar[i].len; k++) {
                    ru_cellof(i, 0, k, &r, &c);
                    if (r < 0 || r >= RUSH_N || c < 0 || c >= RUSH_N) bad++;
                }
                if (g_ruCar[i].len < 2) bad++;
            }
            for (i = 0; i < g_ruN; i++) {
                int j;
                for (j = i + 1; j < g_ruN; j++) {
                    int ki;
                    int kj;
                    for (ki = 0; ki < g_ruCar[i].len; ki++) {
                        int ri;
                        int ci;
                        ru_cellof(i, 0, ki, &ri, &ci);
                        for (kj = 0; kj < g_ruCar[j].len; kj++) {
                            int rj;
                            int cj;
                            ru_cellof(j, 0, kj, &rj, &cj);
                            if (ri == rj && ci == cj) bad++;
                        }
                    }
                }
            }
        }
        if (f) fprintf(f, "rush_levels: n=%d bad=%d %s\n", RUSH_LV_COUNT, bad,
                       bad ? "FAIL" : "OK");
        if (!bad) pass++;
        total++;

        /* 每辆车都得落在有门的行/列上, 否则这辈子出不去 */
        for (lv = 0; lv < RUSH_LV_COUNT; lv++) {
            int i;
            rush_new(lv);
            for (i = 0; i < g_ruN; i++) {
                int side;
                int idx;
                if (g_ruCar[i].dir >= 2) { side = 2; idx = g_ruCar[i].y; }
                else                     { side = 0; idx = g_ruCar[i].x; }
                if (!ru_gate(side, idx) && !ru_gate(side + 1, idx)) bad++;
            }
        }
        if (f) fprintf(f, "rush_gate: 每车都在有门的行/列 bad=%d %s\n",
                       bad, bad ? "FAIL" : "OK");
        if (!bad) pass++;
        total++;

        /* 21 关逐关回放解法: 用游戏自己的滑动/出门规则跑一遍, 必须关关能全清 */
        bad = 0;
        steps = 0;
        for (lv = 0; lv < RUSH_LV_COUNT; lv++) {
            const char *p;

            rush_new(lv);
            p = RUSH_SOL[lv];
            while (*p) {
                int i;
                int sh;
                int d;
                int lim;

                i = ru_atoi(&p);
                sh = ru_atoi(&p);
                if (i < 0 || i >= g_ruN || g_ruCar[i].out || !sh) { bad++; break; }
                d = (sh > 0) ? 1 : -1;
                lim = ru_exit_shift(i, d);
                if (lim) {
                    if (sh != lim) { bad++; break; }
                } else if ((sh > 0 ? sh : -sh) > ru_room(i, d)) {
                    bad++;
                    break;
                }
                ru_shift(i, sh);
                steps++;
            }
            if (g_ruOut != g_ruN) bad++;
        }
        ok = (bad == 0);
        if (f) fprintf(f, "rush_replay: 21 关按解法回放 bad=%d 总步=%d %s\n",
                       bad, steps, ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;

        /* 机制: 能出门的车开走 -> 计数 +1; 挪不出去的车也能前后推 */
        rush_new(0);
        ok = 0;
        for (lv = 0; lv < g_ruN; lv++)
            if (ru_exit_shift(lv, 1) || ru_exit_shift(lv, -1)) { ok = 1; break; }
        if (ok) {
            int b0;
            b0 = g_ruOut;
            g_gMoves = 0;
            ru_go(NULL, lv);
            ok = g_ruCar[lv].out && g_ruOut == b0 + 1 && g_gMoves == 1;
        }
        if (f) fprintf(f, "rush_exit: 首辆车开出去 out=%d/%d %s\n",
                       g_ruOut, g_ruN, ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;

        rush_new(0);
        ok = 0;
        for (lv = 0; lv < g_ruN; lv++) {
            int d;
            int x0;
            int y0;
            if (g_ruCar[lv].out) continue;
            d = (ru_room(lv, 1) >= ru_room(lv, -1)) ? 1 : -1;
            if (ru_room(lv, d) <= 0) continue;
            x0 = g_ruCar[lv].x;
            y0 = g_ruCar[lv].y;
            ru_push(NULL, lv, d);
            ok = (g_ruCar[lv].x != x0 || g_ruCar[lv].y != y0);
            break;
        }
        if (f) fprintf(f, "rush_push: 沿轴推一格 %s\n", ok ? "OK" : "FAIL");
        if (ok) pass++;
        total++;
    }

    /* 数独: 唯一解 + 固定格数 + 生成耗时 + 填满即胜 */
    {
        int lv;
        int bad;
        int ok;
        bad = 0;
        for (lv = 0; lv < SD_LV_COUNT; lv += SD_LV_COUNT - 1) {
            int cnt = 0;
            int fixed = 0;
            int i;
            sd_new(lv);
            for (i = 0; i < 81; i++) if (g_sdFix[i]) fixed++;
            g_sdNodes = 0;
            sd_count(g_sdG, &cnt, 3);
            if (cnt != 1) bad++;
            if (fixed < 27) bad++;
        }
        if (f) fprintf(f, "sd_unique: bad=%d %s\n", bad, bad ? "FAIL" : "OK");
        if (!bad) pass++;
        total++;

        t0 = GetTickCount();
        sd_new(SD_LV_COUNT - 1);
        t1 = GetTickCount();
        if (f) fprintf(f, "sd_gen_ms: hard=%dms\n", (int)(t1 - t0));

        sd_new(0);
        {
            int i;
            for (i = 0; i < 81; i++) if (!g_sdFix[i]) g_sdG[i] = g_sdS[i];
            sd_check();
            ok = g_gWin;
            if (f) fprintf(f, "sd_win: win=%d %s\n", g_gWin, ok ? "OK" : "FAIL");
            if (ok) pass++;
            total++;
        }
    }

    /* 置顶开关 + 标题栏可拖动 */
    game_open(GAME_MEMO);
    pump_msgs(6);
    if (g_gWnd) {
        int t0;
        int t1;
        int drag;
        int px;
        int py;
        t0 = g_gTopMost;
        px = g_gPin.x + g_gPin.w / 2;
        py = g_gPin.y + g_gPin.h / 2;
        SendMessageW(g_gWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(px, py));
        SendMessageW(g_gWnd, WM_LBUTTONUP, 0, MAKELPARAM(px, py));
        t1 = g_gTopMost;
        SendMessageW(g_gWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(GS(30), GS(30)));
        drag = g_gDragTitle;
        SendMessageW(g_gWnd, WM_LBUTTONUP, 0, MAKELPARAM(GS(30), GS(30)));
        if (f) fprintf(f, "gwin: topmost %d->%d drag_title=%d %s\n", t0, t1, drag,
                       (t1 != t0 && drag) ? "OK" : "FAIL");
        if (t1 != t0 && drag) pass++;
        total++;
        DestroyWindow(g_gWnd);
        pump_msgs(4);
    }

    if (f) {
        fprintf(f, "RESULT=%s (%d/%d)\n", (pass == total) ? "PASS" : "FAIL", pass, total);
        fclose(f);
    }
}


/* 小游戏取证: 四款各开一次窗口, PrintWindow 抓客户区 */
static void run_game_shot(void)
{
    FILE *f;
    int k;
    int ok;
    char fn[32];

    f = fopen("gameshot.txt", "w");
    for (k = 1; k <= GAME_COUNT; k++) {
        game_open(k);
        if (!g_gWnd) {
            if (f) fprintf(f, "game%d: window failed\n", k);
            continue;
        }
        ShowWindow(g_gWnd, SW_SHOW);
        UpdateWindow(g_gWnd);
        pump_msgs(10);
        /* 抓图前先做一步: 扫雷点开中心, 翻牌翻开几张, 否则抓到的是空盘看不出东西 */
        if (g_gameKind == GAME_TETRIS || g_gameKind == GAME_LINK) {
            DWORD ta;
            DWORD tb;
            int q;
            ta = GetTickCount();
            for (q = 0; q < 10; q++) {
                InvalidateRect(g_gWnd, NULL, FALSE);
                UpdateWindow(g_gWnd);
            }
            tb = GetTickCount();
            if (f) fprintf(f, "repaint%d: 10 frames = %d ms (%.1f ms/frame)\n",
                           k, (int)(tb - ta), (float)(tb - ta) / 10.0f);
        }
        if (g_gameKind == GAME_MATCH) {
            DWORD t9;
            DWORD t10;
            int n9;
            t9 = GetTickCount();
            for (n9 = 0; n9 < 10; n9++) {
                InvalidateRect(g_gWnd, NULL, FALSE);
                UpdateWindow(g_gWnd);
            }
            t10 = GetTickCount();
            if (f) fprintf(f, "mt_repaint: 10 frames = %d ms (%.1f ms/frame)\n",
                           (int)(t10 - t9), (float)(t10 - t9) / 10.0f);
            pump_msgs(4);
            /* 交换滑到一半, 抓一张"正在换位" */
            {
                int sa;
                int sb;
                sa = -1;
                sb = -1;
                if (mt_find_move(&sa, &sb)) {
                    mt_begin(sa, sb);
                    g_mtSwapT = MT_SWAP_MS / 2;
                    InvalidateRect(g_gWnd, NULL, FALSE);
                    UpdateWindow(g_gWnd);
                    rem_snap(g_gWnd, "game-7-swap.bmp");
                    mt_commit();
                    /* 刚消完那批还在碎 */
                    g_mtAnimT = 0;
                    {
                        int i3;
                        for (i3 = 0; i3 < g_mtDieN; i3++) g_mtDie[i3].t = MT_DIE_MS / 2;
                    }
                    InvalidateRect(g_gWnd, NULL, FALSE);
                    UpdateWindow(g_gWnd);
                    rem_snap(g_gWnd, "game-7-die.bmp");
                    g_mtDieN = 0;
                }
            }
            /* 七枚图腾各摆一枚, 抓一张"七神像全家福" */
            {
                int k2;
                mt_new(0);
                for (k2 = 0; k2 < MT_K; k2++) g_mtPow[k2] = 0;
                g_mtPow[12] = 1;                 /* (1,4) 红·火焰 */
                g_mtPow[17] = 2;                 /* (2,1) 白·变色 */
                g_mtPow[25] = 3;                 /* (3,1) 绿·丰收 */
                g_mtPow[31] = 4;                 /* (3,7) 蓝·守卫 */
                g_mtPow[40] = 5;                 /* (5,0) 紫·礼物 */
                g_mtPow[43] = 6;                 /* (5,3) 橙·时间 */
                g_mtPow[55] = 7;                 /* (6,7) 黄·财富 */
                g_gMoves = 8;
                g_gScore = 1600;
                g_mtGot[g_mtTarget - 1] = 4;
                InvalidateRect(g_gWnd, NULL, FALSE);
                UpdateWindow(g_gWnd);
                rem_snap(g_gWnd, "game-7-pow.bmp");
            }
            /* 再冻一帧爆炸 + 闪电特效在中段, 抓一张"特效中" */
            {
                mt_new(0);
                g_mtFxn = 0;
                mt_fx_add(3, 3, 1);
                g_mtFx[g_mtFxn - 1].t = MT_FX_MS / 2;
                mt_fx_add(4, 5, 4);
                g_mtFx[g_mtFxn - 1].t = MT_FX_MS * 3 / 10;
                mt_fx_add(5, 1, 3);
                g_mtFx[g_mtFxn - 1].t = MT_FX_MS * 2 / 5;
                InvalidateRect(g_gWnd, NULL, FALSE);
                UpdateWindow(g_gWnd);
                rem_snap(g_gWnd, "game-7-fx.bmp");
                g_mtFxn = 0;                     /* 别把特效留到后面的抓图里 */
            }
            /* 造一次真消, 冻在"刚落地"那一刻抓一张 */
            {
                int fa;
                int fb;
                int fd;
                int t2;
                int r2;
                int c2;
                int a2;
                fa = -1;
                fb = -1;
                fd = -1;
                for (r2 = 0; r2 < MT_N && fa < 0; r2++)
                    for (c2 = 0; c2 < MT_N && fa < 0; c2++) {
                        a2 = r2 * MT_N + c2;
                        if (c2 + 1 < MT_N) {
                            t2 = g_mt[a2]; g_mt[a2] = g_mt[a2 + 1]; g_mt[a2 + 1] = t2;
                            if (mt_find_marks() > 0) { fa = r2; fb = c2; fd = 0; }
                            t2 = g_mt[a2]; g_mt[a2] = g_mt[a2 + 1]; g_mt[a2 + 1] = t2;
                        }
                        if (fa < 0 && r2 + 1 < MT_N) {
                            t2 = g_mt[a2]; g_mt[a2] = g_mt[a2 + MT_N]; g_mt[a2 + MT_N] = t2;
                            if (mt_find_marks() > 0) { fa = r2; fb = c2; fd = 1; }
                            t2 = g_mt[a2]; g_mt[a2] = g_mt[a2 + MT_N]; g_mt[a2 + MT_N] = t2;
                        }
                    }
                if (fa >= 0) {
                    int aa;
                    int bb;
                    aa = fa * MT_N + fb;
                    bb = (fd == 0) ? (fa * MT_N + fb + 1) : ((fa + 1) * MT_N + fb);
                    mt_begin(aa, bb);
                    mt_commit();
                }
                g_mtAnimT = MT_ANIM_MS / 2;      /* 走一半行程, 下落看得出来 */
                InvalidateRect(g_gWnd, NULL, FALSE);
                UpdateWindow(g_gWnd);
                rem_snap(g_gWnd, "game-7-drop.bmp");
                if (f) fprintf(f, "mt_drop: pair=%d,%d dir=%d score=%d animT=%d\n",
                               fa, fb, fd, g_gScore, g_mtAnimT);
            }
        }

        if (g_gameKind == GAME_MINE) {
            DWORD t0;
            DWORD t1;
            int n;
            mine_reveal(g_mineC * (g_mineR / 2) + g_mineC / 2);
            t0 = GetTickCount();
            for (n = 0; n < 5; n++) {
                InvalidateRect(g_gWnd, NULL, FALSE);
                UpdateWindow(g_gWnd);
            }
            t1 = GetTickCount();
            if (f) fprintf(f, "mine_repaint: 5 frames = %d ms (%.1f ms/frame)\n",
                           (int)(t1 - t0), (float)(t1 - t0) / 5.0f);
            pump_msgs(4);
        } else if (g_gameKind == GAME_MEMO) {
            int a;
            int b;
            int i;
            int j;
            a = -1;
            b = -1;
            for (i = 0; i < 16 && a < 0; i++)
                for (j = i + 1; j < 16; j++)
                    if (g_memo[i] == g_memo[j]) {
                        a = i;
                        b = j;
                        break;
                    }
            if (a >= 0) {
                g_memoUp[a] = 1;
                g_memoDone[a] = 1;
                g_memoUp[b] = 1;
                g_memoDone[b] = 1;
            }
            for (i = 0; i < 16; i++)
                if (!g_memoUp[i] && g_memoUp[(i + 1) % 16] == 0) {
                    g_memoUp[i] = 1;
                    break;
                }
            InvalidateRect(g_gWnd, NULL, FALSE);
            UpdateWindow(g_gWnd);
            pump_msgs(4);
        }
        sprintf(fn, "game-%d.bmp", k);
        ok = rem_snap(g_gWnd, fn);
        if (f)
            fprintf(f, "game%d kind=%d br=%d bc=%d cell=%d h=%d w=%d ui=%.2f s=%.2f snap=%d moves=%d\n",
                    k, g_gameKind, g_br, g_bc, g_cell, game_win_h(), GS(g_gVW),
                    (double)g_uiScale, (double)g_gameS, ok, g_gMoves);
        DestroyWindow(g_gWnd);
        pump_msgs(4);
    }
    /* 关底也抓一张: 推箱子最后一关、水管第 3 关(8×8), 免得只验到第一关 */
    game_open(GAME_SOKO);
    pump_msgs(6);
    if (g_gWnd) {
        soko_new(SOKO_LV_COUNT - 1);
        game_layout();
        SetWindowPos(g_gWnd, NULL, 0, 0, GS(g_gVW), game_win_h(), SWP_NOMOVE | SWP_NOZORDER);
        game_region(g_gWnd, GS(g_gVW), game_win_h());
        InvalidateRect(g_gWnd, NULL, TRUE);
        UpdateWindow(g_gWnd);
        pump_msgs(4);
        ok = rem_snap(g_gWnd, "game-soko8.bmp");
        if (f) fprintf(f, "soko8 snap=%d\n", ok);
        DestroyWindow(g_gWnd);
        pump_msgs(4);
    }
    game_open(GAME_PIPE);
    pump_msgs(6);
    if (g_gWnd) {
        pipe_new(PIPE_COUNT - 1);
        game_layout();
        SetWindowPos(g_gWnd, NULL, 0, 0, GS(g_gVW), game_win_h(), SWP_NOMOVE | SWP_NOZORDER);
        game_region(g_gWnd, GS(g_gVW), game_win_h());
        InvalidateRect(g_gWnd, NULL, TRUE);
        UpdateWindow(g_gWnd);
        pump_msgs(4);
        ok = rem_snap(g_gWnd, "game-pipe6.bmp");
        if (f) fprintf(f, "pipe6 snap=%d br=%d bc=%d cell=%d\n", ok, g_br, g_bc, g_cell);
        DestroyWindow(g_gWnd);
        pump_msgs(4);
    }
    /* 连连看: 摆一个必通的拐角局面, 抓「连线」和「销毁」两帧 */
    game_open(GAME_LINK);
    pump_msgs(6);
    if (g_gWnd) {
        int li;
        int lj;

        lk_new(0);
        for (li = 0; li < LK_H; li++)
            for (lj = 0; lj < LK_W; lj++) g_lk[li][lj] = 0;
        g_lk[2][2] = 4;
        g_lk[6][6] = 4;
        g_lk[2][4] = 1;
        g_lk[2][5] = 1;
        g_lk[4][6] = 2;
        g_lkLeft = 5;
        g_gMoves = 0;
        g_gScore = 0;
        lk_click(1, 1);
        lk_click(5, 5);                /* 只剩一个拐, 走 (2,2)->(6,2)->(6,6) */
        InvalidateRect(g_gWnd, NULL, TRUE);
        UpdateWindow(g_gWnd);
        pump_msgs(1);
        ok = rem_snap(g_gWnd, "game-link-line.bmp");
        if (f) fprintf(f, "link_line: snap=%d fxT=%d pts=%d moves=%d\n", ok, g_lkFxT, g_lkNp, g_gMoves);
        g_lkFxT = 4;                   /* 跳到收缩中段 */
        InvalidateRect(g_gWnd, NULL, TRUE);
        UpdateWindow(g_gWnd);
        pump_msgs(1);
        ok = rem_snap(g_gWnd, "game-link-die.bmp");
        if (f) fprintf(f, "link_die: snap=%d fxT=%d\n", ok, g_lkFxT);
        KillTimer(g_gWnd, GT_LINK);
        DestroyWindow(g_gWnd);
        pump_msgs(4);
    }
    if (f) fclose(f);
    dbg_log("gameshot done");
}

/* 提醒面板取证: PrintWindow 抓客户区, 存 32bpp bmp 再交给 tools/to_png.py */
static void run_rem_shot(void)
{
    WNDCLASSEX wc;
    RECT wr;
    FILE *f;
    int ok1;
    int ok2;

    if (!init_gfx()) return;
    g_userScale = 1.0f;
    compute_scale();
    if (!surface_create(&g_pet, g_winW, g_winH)) return;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = g_inst;
    wc.lpszClassName = "ZetaPetWindow";
    RegisterClassEx(&wc);
    g_winX = 300;
    g_winY = 160;
    g_hwnd = CreateWindowEx(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                            "ZetaPetWindow", "ZetaPet", WS_POPUP,
                            g_winX, g_winY, g_winW, g_winH, NULL, NULL, g_inst, NULL);

    /* 摆满 6 条提醒, 列表区才有内容可验 */
    memset(g_rem, 0, sizeof(g_rem));
    {
        int k;
        for (k = 0; k < MAX_REMINDERS; k++) {
            g_rem[k].used = 1;
            g_rem[k].enabled = 1;
            g_rem[k].repeat = REM_REP_DAILY;
            g_rem[k].year = 2026;
            g_rem[k].month = 11;
            g_rem[k].day = 13;
            g_rem[k].hour = 9 + k;
            g_rem[k].minute = 30;
            g_rem[k].second = 0;
            sprintf(g_rem[k].text, "%s%d", S_REM_TITLE, k + 1);
        }
        g_rem[0].repeat = REM_REP_WEEKLY;
        g_rem[0].week = (1 << 0) | (1 << 2) | (1 << 4);   /* 周一 + 周三 + 周五 */
        reminders_recount();
    }

    reminder_panel_open();
    pump_msgs(40);
    if (!g_remWnd) return;
    g_remRepeat = REM_REP_WEEKLY;
    g_remWeek = (1 << 0) | (1 << 2) | (1 << 4);       /* 一天多选, 让截图看得出来 */
    if (g_remTextEdit) SetWindowTextW(g_remTextEdit, wide(S_REM_TITLE));

    /* 第一张: 第一行停在悬停态, 截得到「改 / 删」按钮 */
    g_remHoverRow = 0;
    g_remConfirmRow = -1;
    RedrawWindow(g_remWnd, NULL, NULL, 0x0001 | 0x0004 | 0x0080 | 0x0100);
    pump_msgs(40);
    ok1 = rem_snap(g_remWnd, "reminder.bmp");

    /* 第二张: 第二行进入删除确认态 */
    g_remHoverRow = 1;
    g_remConfirmRow = 1;
    RedrawWindow(g_remWnd, NULL, NULL, 0x0001 | 0x0004 | 0x0080 | 0x0100);
    pump_msgs(40);
    ok2 = rem_snap(g_remWnd, "reminder2.bmp");

    f = fopen("remshot.txt", "w");
    if (f) {
        HitBox yb;
        HitBox nb;
        GetClientRect(g_remWnd, &wr);
        rem_confirm_boxes(1, &yb, &nb);
        fprintf(f, "panel=%dx%d printwindow=%d,%d rows=%d\n",
                wr.right, wr.bottom, ok1, ok2, g_hbRowCount);
        fprintf(f, "confirm_yes=%d,%d,%dx%d confirm_no=%d,%d,%dx%d fit=%s\n",
                yb.x, yb.y, yb.w, yb.h, nb.x, nb.y, nb.w, nb.h,
                (nb.x + nb.w <= wr.right) ? "OK" : "FAIL");
        fclose(f);
    }
    DestroyWindow(g_remWnd);
    DestroyWindow(g_hwnd);
}

/* 对齐自检: 缩放后弹菜单, 把「窗口 rect 抓屏」和「菜单渲染缓冲」都存下来比对 */
static void run_align(void)
{
    WNDCLASSEX wc;
    BITMAPINFO bmi;
    void *bits = NULL;
    HBITMAP dib;
    HDC sdc;
    HDC mdc;
    RECT r;
    FILE *f;
    int w;
    int h;

    f = fopen("align.txt", "w");
    if (!f) return;
    fprintf(f, "init_gfx=%d\n", init_gfx());
    compute_scale();
    g_userScale = 0.25f;          /* 模拟用户已经缩到 25% 后再右键 */
    compute_scale();
    fprintf(f, "after_zoom: user=%.2f pet_scale=%.2f win=%dx%d menu_scale=%.2f\n",
            g_userScale, g_scale, g_winW, g_winH, g_menuScale);
    if (!surface_create(&g_pet, g_winW, g_winH)) { fprintf(f, "surface FAIL\n"); fclose(f); return; }

    g_winX = 200;
    g_winY = 200;
    g_hwnd = pet_window_create(g_winX, g_winY, g_winW, g_winH);
    if (!g_hwnd) { fprintf(f, "window FAIL\n"); fclose(f); return; }

    menu_open();
    if (!g_menuWnd) { fprintf(f, "menu FAIL\n"); fclose(f); return; }
    Sleep(200);
    GetWindowRect(g_menuWnd, &r);
    w = g_menuSfc.w;
    h = g_menuSfc.h;
    fprintf(f, "menu_window_rect=%d,%d,%d,%d  rect_size=%dx%d  surface=%dx%d\n",
            (int)r.left, (int)r.top, (int)r.right, (int)r.bottom,
            (int)(r.right - r.left), (int)(r.bottom - r.top), w, h);
    fprintf(f, "menu_draw_origin=%d,%d\n", g_menuX, g_menuY);

    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    dib = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    sdc = GetDC(NULL);
    mdc = CreateCompatibleDC(sdc);
    SelectObject(mdc, dib);
    BitBlt(mdc, 0, 0, w, h, sdc, (int)r.left, (int)r.top, SRCCOPY);
    save_bmp32("align-screen.bmp", bits, w, h, w * 4);
    save_bmp32("align-ref.bmp", g_menuSfc.bits, w, h, g_menuSfc.stride);

    /* 气泡自检: 25% 缩放下也必须是 14 号固定字号的独立窗口 */
    lstrcpynW(g_bubbleText, wide(S_FB_TAP_1), 95);
    g_bubbleStart = now_sec();
    g_bubbleOn = 1;
    bubble_update(g_bubbleStart);
    Sleep(150);
    if (g_bubWnd) {
        GetWindowRect(g_bubWnd, &r);
        fprintf(f, "bubble_window_rect=%d,%d size=%dx%d bubble_surface=%dx%d\n",
                (int)r.left, (int)r.top, (int)(r.right - r.left), (int)(r.bottom - r.top), g_bub.w, g_bub.h);
        if (g_bub.w > 0 && g_bub.h > 0) {
            bmi.bmiHeader.biWidth = g_bub.w;
            bmi.bmiHeader.biHeight = -g_bub.h;
            dib = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
            SelectObject(mdc, dib);
            BitBlt(mdc, 0, 0, g_bub.w, g_bub.h, sdc, (int)r.left, (int)r.top, SRCCOPY);
            save_bmp32("bubble-screen.bmp", bits, g_bub.w, g_bub.h, g_bub.w * 4);
        }
    } else {
        fprintf(f, "bubble_window=NONE\n");
    }
    g_bubbleOn = 0;
    bubble_update(now_sec());

    DeleteObject(dib);
    DeleteDC(mdc);
    ReleaseDC(NULL, sdc);
    menu_close();
    DestroyWindow(g_hwnd);
    fprintf(f, "RESULT=DONE\n");
    fclose(f);
}

/* --quicktest: 真建一个文件, 记下路径, 再删掉; 用来验证"新建"链路真的通 */
static void run_quicktest(void)
{
    FILE *f;
    char dir[MAX_PATH];
    char buf[512];
    int before;
    int exist;
    int i;

    if (!init_gfx()) return;
    f = fopen("quicktest.txt", "w");
    if (!f) return;
    quick_build();
    fprintf(f, "rows=%d new=%d app=%d\n", g_qcount, g_qnew, g_qapp);
    if (!desktop_dir(dir, MAX_PATH)) {
        fprintf(f, "desktop: NOT_FOUND\n");
        fclose(f);
        return;
    }
    fprintf(f, "desktop: %s\n", dir);
    before = shellnew_probe(".txt", NULL, 0);
    fprintf(f, "txt_shellnew: %d\n", before);
    for (i = 0; i < NEW_DEF_COUNT; i++) {
        g_lastNewPath[0] = 0;
        quick_new_file(i);
        strncpy(buf, g_lastNewPath, sizeof(buf) - 1);
        buf[sizeof(buf) - 1] = 0;
        exist = 0;
        if (buf[0]) {   /* 文件名是 UTF-8, 判断存在必须走宽字符, 否则假阴性 */
            WCHAR wp[MAX_PATH];
            build_wpath(dir, buf, wp, MAX_PATH);
            exist = wfile_exists(wp);
        }
        fprintf(f, "new%d %s: %s %s\n", i, NEW_DEFS[i].ext,
                exist ? "CREATED" : "skip/fail", buf);
    }
    fclose(f);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow)
{
    g_inst = hInst;
    WNDCLASSEX wc;
    MSG msg;
    char buf[128];
    const char *cmdline;

    cmdline = GetCommandLineA();
    ensure_dpi_aware();
    srand((unsigned)GetTickCount());   /* 自主行为的随机节奏每次启动都不同 */
    if (cmdline && (strstr(cmdline, "--selftest") || strstr(cmdline, "--shot") ||
                    strstr(cmdline, "--menushot") || strstr(cmdline, "--diag") ||
                    strstr(cmdline, "--quicktest") ||
                    strstr(cmdline, "--align") ||
                    strstr(cmdline, "--remshot") || strstr(cmdline, "--toastshot") ||
                    strstr(cmdline, "--qpshot") || strstr(cmdline, "--gameshot") || strstr(cmdline, "--gametest") ||
                    strstr(cmdline, "--frameshot") ||
                    strstr(cmdline, "--bench"))) {
        g_diagMode = 1;
    }
    if (cmdline && strstr(cmdline, "--verbose")) g_verbose = 1;
    config_init();
    config_load();          /* 皮肤 / 缩放 / 位置 / 久坐开关 都从 ini 恢复 */
    apps_path_init();       /* 自定义快捷: 独立 apps.ini, 不跟 deskpet.ini 混放 */
    apps_load();
    if (!g_diagMode) autorun_refresh();   /* 校正搬迁后失效的开机自启路径 */
    if (cmdline && strstr(cmdline, "--selftest")) {
        run_selftest();
        return 0;
    }
    if (cmdline && strstr(cmdline, "--shot")) {
        run_shot();
        return 0;
    }
    if (cmdline && strstr(cmdline, "--frameshot")) {
        run_frameshot();
        return 0;
    }
    if (cmdline && strstr(cmdline, "--menushot")) {
        run_menu_shot();
        return 0;
    }
    if (cmdline && strstr(cmdline, "--diag")) {
        run_diag();
        return 0;
    }
    if (cmdline && strstr(cmdline, "--quicktest")) {
        run_quicktest();
        return 0;
    }
    if (cmdline && strstr(cmdline, "--align")) {
        run_align();
        return 0;
    }
    if (cmdline && strstr(cmdline, "--bench")) {
        run_bench();
        return 0;
    }
    if (cmdline && strstr(cmdline, "--remshot")) {
        run_rem_shot();
        return 0;
    }
    if (cmdline && strstr(cmdline, "--qpshot")) {
        run_qp_shot();
        return 0;
    }

    if (cmdline && strstr(cmdline, "--gameshot")) {
        run_game_shot();
        return 0;
    }

    if (cmdline && strstr(cmdline, "--gametest")) {
        run_game_test();
        return 0;
    }
    if (cmdline && strstr(cmdline, "--toastshot")) {
        run_toastshot();
        return 0;
    }

    if (!init_gfx()) {
        MessageBoxW(NULL, L"GDI+ 初始化失败", L"泽塔桌宠", MB_OK | MB_ICONERROR);
        return 1;
    }
    compute_scale();
    if (!surface_create(&g_pet, g_winW, g_winH)) {
        MessageBoxW(NULL, L"渲染表面创建失败", L"泽塔桌宠", MB_OK | MB_ICONERROR);
        return 1;
    }

    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;              /* 才能收到 WM_LBUTTONDBLCLK: 双击开便笺 */
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = load_app_icon(GetSystemMetrics(SM_CXICON));      /* 注入的图标(失败为 NULL, 不影响) */
    wc.hIconSm = load_app_icon(GetSystemMetrics(SM_CXSMICON));
    wc.lpszClassName = "ZetaPetWindow";
    RegisterClassEx(&wc);

    if (!g_cfgPosValid) {
        /* 没存档: 落在整个虚拟桌面的右下角, 多屏也贴最右 */
        g_winX = GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN) - g_winW - 48;
        g_winY = GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN) - g_winH - 96;
    } else {
        clamp_to_screen();
    }

    g_hwnd = CreateWindowEx(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                            "ZetaPetWindow", "ZetaPet", WS_POPUP,
                            g_winX, g_winY, g_winW, g_winH, NULL, NULL, hInst, NULL);
    if (!g_hwnd) {
        MessageBoxW(NULL, L"创建窗口失败", L"泽塔桌宠", MB_OK | MB_ICONERROR);
        return 1;
    }

    render_scene(now_sec());
    sprintf(buf, "created dpi=%.2f scale=%.2f size=%dx%d at=%d,%d", g_dpiScale, g_scale, g_winW, g_winH, g_winX, g_winY);
    dbg_log(buf);
    present();
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    UpdateWindow(g_hwnd);

    if (cmdline && strstr(cmdline, "--gperf")) g_perfMode = 1;   /* 取证: 5 秒后自动关窗落 gperf.txt */
    if (cmdline && strstr(cmdline, "--game")) {      /* 调试: 直接开第 N 款 */
        int gk;
        gk = atoi(strstr(cmdline, "--game") + 6);
        if (gk < 1 || gk > GAME_COUNT) gk = 1;
        game_open(gk);
        if (gk == GAME_RUSH && strstr(cmdline, "--rushdemo")) {
            int i;
            int d;

            for (i = 0; i < g_ruN; i++) {
                d = (g_ruCar[i].dir == 0 || g_ruCar[i].dir == 2) ? -1 : 1;
                if (ru_exit_shift(i, d) || ru_exit_shift(i, -d)) {
                    ru_go(g_gWnd, i);
                    break;
                }
            }
        }
        if (gk == GAME_LINK && strstr(cmdline, "--linkdemo")) {
            int li;
            int lj;

            for (li = 0; li < LK_H; li++)
                for (lj = 0; lj < LK_W; lj++) g_lk[li][lj] = 0;
            g_lk[2][2] = 4;
            g_lk[6][6] = 4;
            g_lk[2][4] = 1;
            g_lk[2][5] = 1;
            g_lk[4][6] = 2;
            g_lkLeft = 5;
            g_gMoves = 0;
            g_gScore = 0;
            InvalidateRect(g_gWnd, NULL, FALSE);
        }
    }

    RegisterHotKey(g_hwnd, ID_HOTKEY, MOD_CONTROL | MOD_ALT, 'H');

    g_trayIcon = create_tray_icon();
    tray_add();

    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return 0;
}

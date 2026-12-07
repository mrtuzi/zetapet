/* mkres.c -- 给 tcc 编出来的 PE 补一节 .rsrc（VERSIONINFO + 图标），不依赖 Python。
 *
 * tcc 没有资源编译器，也不能链接 .res，所以资源只能事后塞进去：
 *   1. 用 VS_VERSIONINFO 结构现场拼出版本块
 *   2. 读 src\deskpet.ico 里的每个尺寸，做成 RT_ICON，再补一个 RT_GROUP_ICON
 *   3. 三者按资源目录树组织成新的一节 .rsrc，追加到文件尾
 *   4. 回填 NumberOfSections / SizeOfImage / DataDirectory[2] / CheckSum
 *
 * 直接从 tcc 编译，build.bat 会在编 deskpet.exe 之前先编它：
 *   tcc -o tools\mkres.exe tools\mkres.c
 *   tools\mkres.exe deskpet.exe src\deskpet.ico
 *
 * 失败时原 exe 一个字节都不动（全部在内存里拼好才落盘）。
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

#define FILE_ALIGN 0x200
#define SECT_ALIGN 0x1000
#define RT_ICON 3
#define RT_GROUP_ICON 14
#define RT_VERSION 16
#define GROUP_ICON_ID 101
#define MAXR 16

/* ---------------- 可增长缓冲 ---------------- */

typedef struct {
    u8 *p;
    size_t len;
    size_t cap;
} Buf;

static void *xrealloc(void *p, size_t n)
{
    void *q = realloc(p, n);
    if (!q) {
        fprintf(stderr, "mkres: out of memory\n");
        exit(1);
    }
    return q;
}

static void b_need(Buf *b, size_t extra)
{
    if (b->len + extra <= b->cap) return;
    while (b->cap < b->len + extra) b->cap = b->cap ? b->cap * 2 : 4096;
    b->p = (u8 *)xrealloc(b->p, b->cap);
}

static void b_mem(Buf *b, const void *src, size_t n)
{
    b_need(b, n);
    memcpy(b->p + b->len, src, n);
    b->len += n;
}

static void b_zero(Buf *b, size_t n)
{
    b_need(b, n);
    memset(b->p + b->len, 0, n);
    b->len += n;
}

static void b_u8(Buf *b, unsigned v)
{
    u8 c = (u8)v;
    b_mem(b, &c, 1);
}

static void b_u16(Buf *b, unsigned v)
{
    u8 c[2];
    c[0] = (u8)(v & 0xFF);
    c[1] = (u8)((v >> 8) & 0xFF);
    b_mem(b, c, 2);
}

static void b_u32(Buf *b, u32 v)
{
    u8 c[4];
    c[0] = (u8)(v & 0xFF);
    c[1] = (u8)((v >> 8) & 0xFF);
    c[2] = (u8)((v >> 16) & 0xFF);
    c[3] = (u8)((v >> 24) & 0xFF);
    b_mem(b, c, 4);
}

static void b_patch16(Buf *b, size_t at, unsigned v)
{
    b->p[at] = (u8)(v & 0xFF);
    b->p[at + 1] = (u8)((v >> 8) & 0xFF);
}

static void b_patch32(Buf *b, size_t at, u32 v)
{
    b->p[at] = (u8)(v & 0xFF);
    b->p[at + 1] = (u8)((v >> 8) & 0xFF);
    b->p[at + 2] = (u8)((v >> 16) & 0xFF);
    b->p[at + 3] = (u8)((v >> 24) & 0xFF);
}

/* ASCII -> UTF-16LE，带结尾 0（用于 szKey） */
static void b_wsz(Buf *b, const char *s)
{
    for (; *s; s++) {
        b_u16(b, (unsigned char)*s);
    }
    b_u16(b, 0);
}

/* ASCII -> UTF-16LE，不带结尾 0（用于字符串值） */
static void b_wraw(Buf *b, const char *s)
{
    for (; *s; s++) b_u16(b, (unsigned char)*s);
}

static void b_align4(Buf *b, size_t base)
{
    while ((b->len - base) % 4) b_u8(b, 0);
}

/* VS_VERSIONINFO 节点：开头写占位的 wLength，结尾回填 */
static size_t blk_begin(Buf *b, const char *key, unsigned vlen, unsigned wtype)
{
    size_t start = b->len;
    b_u16(b, 0);            /* wLength, 稍后回填 */
    b_u16(b, vlen);          /* wValueLength */
    b_u16(b, wtype);         /* wType */
    b_wsz(b, key);           /* szKey + 对齐用的 0 */
    b_align4(b, start);
    return start;
}

static void blk_end(Buf *b, size_t start)
{
    b_align4(b, start);
    b_patch16(b, start, (unsigned)(b->len - start));
}

/* 字符串值节点：wType=1，wValueLength 按字符数算，含结尾 0（Windows 文档要求） */
static void str_node(Buf *b, const char *name, const char *text)
{
    size_t s = blk_begin(b, name, (unsigned)strlen(text) + 1, 1);
    b_wraw(b, text);
    b_u16(b, 0);
    blk_end(b, s);
}

/* ---------------- VS_VERSIONINFO ---------------- */

#define VER_MAJOR 1
#define VER_MINOR 0
#define VER_BUILD 0
#define VER_REV   0

static void build_versioninfo(Buf *b)
{
    size_t root, sfi, st, vfi, var;
    u32 fms = ((u32)VER_MAJOR << 16) | (u32)VER_MINOR;
    u32 fls = ((u32)VER_BUILD << 16) | (u32)VER_REV;
    char vbuf[32];
    char fbuf[48];

    root = b->len;
    b_u16(b, 0);
    b_u16(b, 52);                 /* wValueLength = sizeof(VS_FIXEDFILEINFO) */
    b_u16(b, 0);
    b_wsz(b, "VS_VERSION_INFO");
    b_align4(b, root);

    b_u32(b, 0xFEEF04BDu);        /* dwSignature */
    b_u32(b, 0x00010000u);        /* dwStrucVersion */
    b_u32(b, fms);                /* dwFileVersionMS */
    b_u32(b, fls);                /* dwFileVersionLS */
    b_u32(b, fms);                /* dwProductVersionMS */
    b_u32(b, fls);                /* dwProductVersionLS */
    b_u32(b, 0x0000003Fu);        /* dwFileFlagsMask */
    b_u32(b, 0x00000000u);        /* dwFileFlags */
    b_u32(b, 0x00040004u);        /* dwFileOS = VOS_NT_WINDOWS32 */
    b_u32(b, 0x00000001u);        /* dwFileType = VFT_APP */
    b_u32(b, 0x00000000u);        /* dwFileSubtype */
    b_u32(b, 0x00000000u);        /* dwFileDateMS */
    b_u32(b, 0x00000000u);        /* dwFileDateLS */
    b_align4(b, root);

    sprintf(vbuf, "%d.%d.%d.%d", VER_MAJOR, VER_MINOR, VER_BUILD, VER_REV);
    sprintf(fbuf, "deskpet.exe");

    sfi = blk_begin(b, "StringFileInfo", 0, 1);
    st = blk_begin(b, "080404b0", 0, 1);        /* zh-CN + Unicode */
    str_node(b, "CompanyName", "ZetaPet");
    str_node(b, "FileDescription", "ZetaPet - pure C desktop pet");
    str_node(b, "FileVersion", vbuf);
    str_node(b, "InternalName", "deskpet");
    str_node(b, "OriginalFilename", fbuf);
    str_node(b, "ProductName", "ZetaPet Desktop Pet");
    str_node(b, "ProductVersion", vbuf);
    str_node(b, "LegalCopyright", "free to use");
    blk_end(b, st);
    blk_end(b, sfi);

    vfi = blk_begin(b, "VarFileInfo", 0, 1);
    var = blk_begin(b, "Translation", 4, 0);
    b_u32(b, 0x04B00804u);        /* 低字 = 语言 0x0804(zh-CN)，高字 = 代码页 0x04B0(Unicode) */
    blk_end(b, var);
    blk_end(b, vfi);

    blk_end(b, root);
}

/* ---------------- .ico ---------------- */

typedef struct {
    unsigned w, h, colors, reserved, planes, bpp;
    u32 size, off;
} IcoEnt;

static int read_file(const char *path, Buf *out)
{
    FILE *f;
    long n;

    f = fopen(path, "rb");
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    n = ftell(f);
    if (n <= 0) { fclose(f); return 0; }
    rewind(f);
    out->len = 0;
    b_need(out, (size_t)n);
    if (fread(out->p, 1, (size_t)n, f) != (size_t)n) { fclose(f); return 0; }
    out->len = (size_t)n;
    fclose(f);
    return 1;
}

static u16 rd16(const u8 *p)
{
    return (u16)(p[0] | (p[1] << 8));
}

static u32 rd32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static u32 align_to(u32 v, u32 a)
{
    return (v + a - 1u) / a * a;
}

/* ---------------- 资源树 ---------------- */

typedef struct {
    unsigned type;
    unsigned name;
    unsigned lang;
    const u8 *data;
    u32 len;
} Res;

static int cmp_res_key(const Res *a, const Res *b)
{
    if (a->type != b->type) return a->type < b->type ? -1 : 1;
    if (a->name != b->name) return a->name < b->name ? -1 : 1;
    return 0;
}

/* 冒泡排序：条数最多 10 个，够用 */
static void sort_res(Res *r, int n, int by_lang)
{
    int i, j;
    for (i = 0; i < n; i++) {
        for (j = 0; j < n - 1 - i; j++) {
            const Res *a = &r[j];
            const Res *b = &r[j + 1];
            int sw = by_lang ? (a->lang > b->lang) : (cmp_res_key(a, b) > 0);
            if (sw) {
                Res t = r[j];
                r[j] = r[j + 1];
                r[j + 1] = t;
            }
        }
    }
}

static void put_dir_hdr(Buf *b, int n)
{
    b_u32(b, 0);         /* Characteristics */
    b_u32(b, 0);         /* TimeDateStamp */
    b_u16(b, 0);         /* MajorVersion */
    b_u16(b, 0);         /* MinorVersion */
    b_u16(b, 0);         /* NumberOfNamedEntries */
    b_u16(b, n);         /* NumberOfIdEntries */
}

static void build_rsrc(const Res *res, int nres, u32 virt_addr, Buf *out)
{
    Res items[MAXR];            /* 按 (type,name) 排好序 */
    Res order[MAXR];            /* 按 (type,name,lang) 排好序 = 数据入口顺序 */
    unsigned types[MAXR];
    unsigned pair_type[MAXR * MAXR];
    unsigned pair_name[MAXR * MAXR];
    u32 type_off[MAXR];
    u32 pair_off[MAXR * MAXR];
    int pair_start[MAXR * MAXR];
    int pair_cnt[MAXR * MAXR];
    u32 order_off[MAXR];
    int nt = 0, npair = 0, no = 0;
    int i, j, k;
    u32 off, dentry_off, blob_start;
    Buf blob;

    memset(&blob, 0, sizeof(blob));
    memcpy(items, res, sizeof(Res) * (size_t)nres);
    sort_res(items, nres, 0);

    /* 1. 收集 type 列表与 (type,name) 对 */
    for (i = 0; i < nres; i++) {
        if (nt == 0 || types[nt - 1] != items[i].type) types[nt++] = items[i].type;
        if (npair == 0 || items[i].type != pair_type[npair - 1] || items[i].name != pair_name[npair - 1]) {
            pair_type[npair] = items[i].type;
            pair_name[npair] = items[i].name;
            pair_start[npair] = 0;
            pair_cnt[npair] = 0;
            npair++;
        }
        pair_cnt[npair - 1]++;
    }

    /* 2. 目录偏移 */
    off = 16 + 8 * (u32)nt;
    for (i = 0; i < nt; i++) {
        int cnt = 0;
        for (j = 0; j < npair; j++) if (pair_type[j] == types[i]) cnt++;
        type_off[i] = off;
        off += 16 + 8 * (u32)cnt;
    }
    for (i = 0; i < npair; i++) {
        pair_off[i] = off;
        off += 16 + 8 * (u32)pair_cnt[i];
    }
    dentry_off = off;
    off += 16 * (u32)nres;
    blob_start = off;

    /* 3. 每个 (type,name) 内部按 lang 升序，形成全局 order[] 与 blob 偏移 */
    for (i = 0; i < npair; i++) {
        Res tmp[MAXR];
        int cnt = 0;
        for (j = 0; j < nres; j++)
            if (items[j].type == pair_type[i] && items[j].name == pair_name[i]) tmp[cnt++] = items[j];
        sort_res(tmp, cnt, 1);
        pair_start[i] = no;
        for (k = 0; k < cnt; k++) {
            while (blob.len % 4) b_u8(&blob, 0);
            order_off[no] = (u32)blob.len;
            b_mem(&blob, tmp[k].data, tmp[k].len);
            order[no++] = tmp[k];
        }
    }

    /* 4. 目录树 */
    put_dir_hdr(out, nt);
    for (i = 0; i < nt; i++) {
        b_u32(out, types[i]);
        b_u32(out, 0x80000000u | type_off[i]);      /* 类型目录：下标与 nt 对齐 */
    }
    for (i = 0; i < nt; i++) {
        int cnt = 0;
        for (j = 0; j < npair; j++) if (pair_type[j] == types[i]) cnt++;
        put_dir_hdr(out, cnt);
        for (j = 0; j < npair; j++) {
            if (pair_type[j] != types[i]) continue;
            b_u32(out, pair_name[j]);
            b_u32(out, 0x80000000u | pair_off[j]);
        }
    }
    for (i = 0; i < npair; i++) {
        put_dir_hdr(out, pair_cnt[i]);
        for (k = 0; k < pair_cnt[i]; k++) {
            int idx = pair_start[i] + k;
            b_u32(out, order[idx].lang);
            b_u32(out, dentry_off + 16u * (u32)idx);
        }
    }

    /* 5. 数据入口 */
    for (i = 0; i < no; i++) {
        b_u32(out, virt_addr + blob_start + order_off[i]);
        b_u32(out, order[i].len);
        b_u32(out, 1200);                            /* CodePage = UTF-16 */
        b_u32(out, 0);
    }

    b_mem(out, blob.p, blob.len);
    free(blob.p);
}

/* ---------------- PE 补丁 ---------------- */

int main(int argc, char **argv)
{
    Buf exe, ico, versioninfo, rsrc;
    const char *exe_path, *ico_path = NULL;
    u32 e_lfanew, coff, nsec, opt_size, opt, magic, dd_off;
    u32 sect_align, file_align, size_of_image, size_of_headers;
    u32 sect_tab, sect_end, room;
    u32 virt_addr, raw_ptr, raw_size, virt_size;
    u32 size_of_headers_new;
    Res res[MAXR];
    int nres = 0;
    u32 ico_count = 0;
    IcoEnt ents[16];
    Buf ico_data;
    size_t i;
    FILE *f;

    if (argc < 2) {
        fprintf(stderr, "usage: mkres.exe <exe> [icon.ico]\n");
        return 2;
    }
    exe_path = argv[1];
    if (argc >= 3) ico_path = argv[2];

    memset(&exe, 0, sizeof(exe));
    memset(&ico, 0, sizeof(ico));
    memset(&versioninfo, 0, sizeof(versioninfo));
    memset(&rsrc, 0, sizeof(rsrc));

    if (!read_file(exe_path, &exe)) {
        fprintf(stderr, "mkres: cannot read %s\n", exe_path);
        return 1;
    }
    if (exe.len < 0x40) {
        fprintf(stderr, "mkres: file too small\n");
        return 1;
    }

    e_lfanew = rd32(exe.p + 0x3C);
    if (e_lfanew + 24 > exe.len || memcmp(exe.p + e_lfanew, "PE\0\0", 4) != 0) {
        fprintf(stderr, "mkres: not a PE file\n");
        return 1;
    }
    coff = e_lfanew + 4;
    nsec = rd16(exe.p + coff + 2);
    opt_size = rd16(exe.p + coff + 16);
    opt = coff + 20;
    magic = rd16(exe.p + opt);
    if (magic == 0x10B) dd_off = 96;
    else if (magic == 0x20B) dd_off = 112;
    else {
        fprintf(stderr, "mkres: unexpected optional header magic 0x%x\n", magic);
        return 1;
    }
    sect_align = rd32(exe.p + opt + 32);
    file_align = rd32(exe.p + opt + 36);
    size_of_image = rd32(exe.p + opt + 56);
    size_of_headers = rd32(exe.p + opt + 60);
    if (file_align != FILE_ALIGN || sect_align != SECT_ALIGN) {
        fprintf(stderr, "mkres: alignment is 0x%x/0x%x, expected 0x200/0x1000\n", file_align, sect_align);
        return 1;
    }

    sect_tab = opt + opt_size;
    sect_end = sect_tab + nsec * 40;
    for (i = 0; i < nsec; i++) {
        const u8 *name = exe.p + sect_tab + i * 40;
        if (memcmp(name, ".rsrc\0", 6) == 0) {
            printf(".rsrc already present, nothing to do\n");
            return 0;
        }
    }

    /* 节表后面没有空位就整体后移一格文件对齐；证书表用文件偏移，存在时拒绝 */
    size_of_headers_new = size_of_headers;
    room = size_of_headers - sect_end;
    if (room < 40) {
        u32 sec_rva = rd32(exe.p + opt + dd_off + 4 * 8);
        if (sec_rva) {
            fprintf(stderr, "mkres: certificate table present, refusing to shift section data\n");
            return 1;
        }
        {
            u32 shift = FILE_ALIGN;
            Buf nb;
            memset(&nb, 0, sizeof(nb));
            b_mem(&nb, exe.p, size_of_headers);
            b_zero(&nb, shift);
            b_mem(&nb, exe.p + size_of_headers, exe.len - size_of_headers);
            free(exe.p);
            exe = nb;
            for (i = 0; i < nsec; i++) {
                u32 ptr = rd32(exe.p + sect_tab + i * 40 + 20);
                if (ptr >= size_of_headers) b_patch32(&exe, sect_tab + i * 40 + 20, ptr + shift);
            }
            size_of_headers_new = size_of_headers + shift;
            b_patch32(&exe, opt + 60, size_of_headers_new);
            room = size_of_headers_new - sect_end;
        }
    }

    /* VERSIONINFO */
    build_versioninfo(&versioninfo);
    res[nres].type = RT_VERSION;
    res[nres].name = 1;
    res[nres].lang = 0x0804;
    res[nres].data = versioninfo.p;
    res[nres].len = (u32)versioninfo.len;
    nres++;

    /* 图标 */
    if (ico_path) {
        memset(&ico_data, 0, sizeof(ico_data));
        if (read_file(ico_path, &ico_data) && ico_data.len > 6) {
            ico_count = rd16(ico_data.p + 4);
            if (ico_count > 8) ico_count = 8;
            for (i = 0; i < ico_count; i++) {
                const u8 *e = ico_data.p + 6 + i * 16;
                ents[i].w = e[0];
                ents[i].h = e[1];
                ents[i].colors = e[2];
                ents[i].reserved = e[3];
                ents[i].planes = rd16(e + 4);
                ents[i].bpp = rd16(e + 6);
                ents[i].size = rd32(e + 8);
                ents[i].off = rd32(e + 12);
                if ((size_t)ents[i].off + ents[i].size > ico_data.len) {
                    fprintf(stderr, "mkres: icon entry %u out of range\n", (unsigned)i);
                    return 1;
                }
                res[nres].type = RT_ICON;
                res[nres].name = (unsigned)i + 1;
                res[nres].lang = 0;
                res[nres].data = ico_data.p + ents[i].off;
                res[nres].len = ents[i].size;
                nres++;
            }
            if (ico_count) {
                Buf grp;
                memset(&grp, 0, sizeof(grp));
                b_u16(&grp, 0);
                b_u16(&grp, 1);
                b_u16(&grp, ico_count);
                for (i = 0; i < ico_count; i++) {
                    b_u8(&grp, ents[i].w);
                    b_u8(&grp, ents[i].h);
                    b_u8(&grp, ents[i].colors);
                    b_u8(&grp, ents[i].reserved);
                    b_u16(&grp, ents[i].planes);
                    b_u16(&grp, ents[i].bpp);
                    b_u32(&grp, ents[i].size);
                    b_u16(&grp, (unsigned)i + 1);
                }
                res[nres].type = RT_GROUP_ICON;
                res[nres].name = GROUP_ICON_ID;
                res[nres].lang = 0;
                res[nres].data = grp.p;
                res[nres].len = (u32)grp.len;
                nres++;
                printf("icon: %u image(s) from %s, group id %d\n", ico_count, ico_path, GROUP_ICON_ID);
            }
        } else {
            printf("icon: %s not found, versioninfo only\n", ico_path);
        }
    }

    virt_addr = align_to(size_of_image, sect_align);
    build_rsrc(res, nres, virt_addr, &rsrc);
    virt_size = (u32)rsrc.len;

    raw_ptr = align_to((u32)exe.len, file_align);
    raw_size = align_to(virt_size, file_align);

    /* 节头写进节表末尾的空位 */
    {
        u8 hdr[40];
        memset(hdr, 0, sizeof(hdr));
        memcpy(hdr, ".rsrc\0\0\0", 8);
        hdr[8] = (u8)(virt_size & 0xFF);
        hdr[9] = (u8)((virt_size >> 8) & 0xFF);
        hdr[10] = (u8)((virt_size >> 16) & 0xFF);
        hdr[11] = (u8)((virt_size >> 24) & 0xFF);
        hdr[12] = (u8)(virt_addr & 0xFF);
        hdr[13] = (u8)((virt_addr >> 8) & 0xFF);
        hdr[14] = (u8)((virt_addr >> 16) & 0xFF);
        hdr[15] = (u8)((virt_addr >> 24) & 0xFF);
        hdr[16] = (u8)(raw_size & 0xFF);
        hdr[17] = (u8)((raw_size >> 8) & 0xFF);
        hdr[18] = (u8)((raw_size >> 16) & 0xFF);
        hdr[19] = (u8)((raw_size >> 24) & 0xFF);
        hdr[20] = (u8)(raw_ptr & 0xFF);
        hdr[21] = (u8)((raw_ptr >> 8) & 0xFF);
        hdr[22] = (u8)((raw_ptr >> 16) & 0xFF);
        hdr[23] = (u8)((raw_ptr >> 24) & 0xFF);
        hdr[36] = 0x40;      /* IMAGE_SCN_INITIALIZED_DATA | IMAGE_SCN_MEM_READ */
        hdr[37] = 0x00;
        hdr[38] = 0x00;
        hdr[39] = 0x40;
        if (sect_end + 40 > exe.len) {
            fprintf(stderr, "mkres: no room for section header\n");
            return 1;
        }
        memcpy(exe.p + sect_end, hdr, 40);
    }

    /* 组装最终文件 */
    {
        Buf out;
        memset(&out, 0, sizeof(out));
        b_mem(&out, exe.p, exe.len);
        b_zero(&out, raw_ptr - (u32)out.len);
        b_mem(&out, rsrc.p, rsrc.len);
        b_zero(&out, raw_size - virt_size);

        b_patch16(&out, coff + 2, nsec + 1);
        b_patch32(&out, opt + 56, align_to(size_of_image + virt_size, sect_align));
        b_patch32(&out, opt + dd_off + 2 * 8, virt_addr);
        b_patch32(&out, opt + dd_off + 2 * 8 + 4, virt_size);
        b_patch32(&out, opt + 64, 0);        /* CheckSum 清零 */

        {
            char tmp[512];
            sprintf(tmp, "%s.tmp", exe_path);
            f = fopen(tmp, "wb");
            if (!f) {
                fprintf(stderr, "mkres: cannot write %s\n", tmp);
                return 1;
            }
            if (fwrite(out.p, 1, out.len, f) != out.len) {
                fclose(f);
                remove(tmp);
                fprintf(stderr, "mkres: short write\n");
                return 1;
            }
            fclose(f);
            remove(exe_path);
            if (rename(tmp, exe_path) != 0) {
                fprintf(stderr, "mkres: cannot replace %s\n", exe_path);
                return 1;
            }
        }
        printf("patched %s: .rsrc at RVA 0x%x, file 0x%x, %u bytes total\n",
               exe_path, virt_addr, raw_ptr, (unsigned)out.len);
    }
    return 0;
}

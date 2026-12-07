/* Hand-written GDI+ flat API declarations for tcc (which ships no gdiplus.h). */
#ifndef GP_FLAT_H
#define GP_FLAT_H

typedef int GpStatus;
typedef float REAL;
typedef unsigned int ARGB;
typedef int GpPixelFormat;

typedef void *GpGraphics;
typedef void *GpBitmap;
typedef void *GpImage;
typedef void *GpBrush;
typedef void *GpPath;
typedef void *GpPen;
typedef void *GpFont;
typedef void *GpFontFamily;
typedef void *GpStringFormat;

typedef struct {
    UINT32 GdiplusVersion;
    void *DebugEventCallback;
    BOOL SuppressBackgroundThread;
    BOOL SuppressExternalCodecs;
} GdiplusStartupInput;

typedef struct {
    INT32 X;
    INT32 Y;
    INT32 Width;
    INT32 Height;
} GpRect;

typedef struct {
    UINT32 Width;
    UINT32 Height;
    INT32 Stride;
    INT32 PixelFormat;
    void *Scan0;
    UINT_PTR Reserved;
} GpBitmapData;

typedef struct {
    REAL X;
    REAL Y;
    REAL Width;
    REAL Height;
} GpRectF;

#define GP_PIXELFORMAT_32BPP_ARGB 0x0026200A
#define GP_IMAGE_LOCK_READ 1
#define GP_COMPOSITING_SOURCE_COPY 1
#define GP_SMOOTHING_ANTIALIAS 4
#define GP_PIXEL_OFFSET_HIGH_QUALITY 2
#define GP_FILL_MODE_WINDING 1
#define GP_UNIT_PIXEL 2
#define GP_FONT_STYLE_REGULAR 0

#define GP_OK 0

GpStatus WINAPI GdiplusStartup(ULONG_PTR *token, GdiplusStartupInput *input, void *output);
void WINAPI GdiplusShutdown(ULONG_PTR token);
GpStatus WINAPI GdipCreateBitmapFromScan0(INT width, INT height, INT stride, GpPixelFormat format, BYTE *scan0, GpBitmap **bitmap);
GpStatus WINAPI GdipGetImageGraphicsContext(GpImage *image, GpGraphics **graphics);
GpStatus WINAPI GdipBitmapLockBits(GpBitmap *bitmap, GpRect *rect, UINT flags, GpPixelFormat format, GpBitmapData *locked);
GpStatus WINAPI GdipBitmapUnlockBits(GpBitmap *bitmap, GpBitmapData *locked);
GpStatus WINAPI GdipDeleteGraphics(GpGraphics *graphics);
GpStatus WINAPI GdipDisposeImage(GpImage *image);
GpStatus WINAPI GdipGraphicsClear(GpGraphics *graphics, ARGB color);
GpStatus WINAPI GdipSetCompositingMode(GpGraphics *graphics, INT mode);
GpStatus WINAPI GdipSetSmoothingMode(GpGraphics *graphics, INT mode);
GpStatus WINAPI GdipSetPixelOffsetMode(GpGraphics *graphics, INT mode);
GpStatus WINAPI GdipCreateSolidFill(ARGB color, GpBrush **brush);
GpStatus WINAPI GdipDeleteBrush(GpBrush *brush);
GpStatus WINAPI GdipSetSolidFillColor(GpBrush *brush, ARGB color);
GpStatus WINAPI GdipSetPenColor(GpPen *pen, ARGB argb);
GpStatus WINAPI GdipCreatePath(INT fillMode, GpPath **path);
GpStatus WINAPI GdipDeletePath(GpPath *path);
GpStatus WINAPI GdipAddPathArc(GpPath *path, REAL x, REAL y, REAL width, REAL height, REAL startAngle, REAL sweepAngle);
GpStatus WINAPI GdipAddPathLine(GpPath *path, REAL x1, REAL y1, REAL x2, REAL y2);
GpStatus WINAPI GdipClosePathFigure(GpPath *path);
GpStatus WINAPI GdipWindingModeOutline(GpPath *path, void *matrix, REAL flatness);
GpStatus WINAPI GdipFillPath(GpGraphics *graphics, GpBrush *brush, GpPath *path);
GpStatus WINAPI GdipDrawPath(GpGraphics *graphics, GpPen *pen, GpPath *path);
GpStatus WINAPI GdipCreatePen1(ARGB color, REAL width, INT unit, GpPen **pen);
GpStatus WINAPI GdipDeletePen(GpPen *pen);
GpStatus WINAPI GdipFillRectangle(GpGraphics *graphics, GpBrush *brush, REAL x, REAL y, REAL width, REAL height);
GpStatus WINAPI GdipFillEllipse(GpGraphics *graphics, GpBrush *brush, REAL x, REAL y, REAL width, REAL height);
GpStatus WINAPI GdipCreateFontFamilyFromName(const WCHAR *name, void *collection, GpFontFamily **family);
GpStatus WINAPI GdipDeleteFontFamily(GpFontFamily *family);
GpStatus WINAPI GdipCreateFont(GpFontFamily *family, REAL size, INT style, INT unit, GpFont **font);
GpStatus WINAPI GdipDeleteFont(GpFont *font);
GpStatus WINAPI GdipDrawString(GpGraphics *graphics, const WCHAR *text, INT length, GpFont *font, GpRectF *layoutRect, GpStringFormat *format, GpBrush *brush);
GpStatus WINAPI GdipMeasureString(GpGraphics *graphics, const WCHAR *string, INT length, GpFont *font, const GpRectF *layoutRect, GpStringFormat *stringFormat, GpRectF *boundingRect, INT *codepointsFitted, INT *linesFilled);GpStatus WINAPI GdipScaleWorldTransform(GpGraphics *graphics, REAL sx, REAL sy, INT order);
GpStatus WINAPI GdipResetWorldTransform(GpGraphics *graphics);

#define GP_MATRIX_APPEND 1

#endif

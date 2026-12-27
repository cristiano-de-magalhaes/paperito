// Image decoding to grayscale at the size it will be shown, in bounded memory.
#pragma once
#include "files.h"
#include "gfx.h"
struct fz_context;
extern fz_context *g_fz;             // shared MuPDF context
bool mupdfInit();

struct ImageInfo { int w = 0, h = 0; };
bool imageSize(ByteSrc &s, ImageInfo &out);                       // reads only the header
// Scales to exactly dw x dh.
bool imageDecode(ByteSrc &s, int dw, int dh, Bitmap &out, std::string *err = nullptr);
void rotate90(Bitmap &b);

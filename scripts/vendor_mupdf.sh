#!/usr/bin/env bash
# Copies the subset of MuPDF that Paperito uses into lib/mupdf.
# Usage: vendor_mupdf.sh <mupdf checkout with submodules>
set -euo pipefail
SRC=$(realpath "$1"); DST=$(realpath "$(dirname "$0")/..")/lib/mupdf
rm -rf "$DST"; mkdir -p "$DST/fonts" "$DST/thirdparty"
cp "$SRC/COPYING" "$DST/"
cp -r "$SRC/include" "$DST/include"
mkdir -p "$DST/source"
cp -r "$SRC/source/fitz" "$SRC/source/pdf" "$DST/source/"
rm -rf "$DST/source/fitz/icc" "$DST"/source/fitz/{tessocr,zxingbarcode}.cpp
for f in Dingbats NimbusMonoPS-Bold NimbusMonoPS-BoldItalic NimbusMonoPS-Italic NimbusMonoPS-Regular \
  NimbusRoman-Bold NimbusRoman-BoldItalic NimbusRoman-Italic NimbusRoman-Regular NimbusSans-Bold \
  NimbusSans-BoldItalic NimbusSans-Italic NimbusSans-Regular StandardSymbolsPS; do
  cp "$SRC/generated/resources/fonts/urw/$f.cff.c" "$DST/fonts/"; done
mkdir -p "$DST/scripts"; cp -r "$SRC/scripts/freetype" "$SRC/scripts/libjpeg" "$DST/scripts/"
T="$SRC/thirdparty"; O="$DST/thirdparty"
mkdir -p "$O/freetype/src"; cp -r "$T/freetype/include" "$O/freetype/"; cp "$T"/freetype/LICENSE* "$O/freetype/"
for d in base cff cid psaux pshinter psnames raster sfnt smooth truetype type1; do cp -r "$T/freetype/src/$d" "$O/freetype/src/"; done
mkdir "$O/libjpeg" "$O/zlib" "$O/jbig2dec"
cp "$T"/libjpeg/*.[ch] "$T/libjpeg/README" "$O/libjpeg/"
cp "$T"/zlib/*.[ch] "$O/zlib/"; cp "$T"/jbig2dec/*.[ch] "$T/jbig2dec/LICENSE" "$O/jbig2dec/"
mkdir -p "$O/openjpeg/src/lib"; cp -r "$T/openjpeg/src/lib/openjp2" "$O/openjpeg/src/lib/"; cp "$T/openjpeg/LICENSE" "$O/openjpeg/"
cat > "$DST/paperito_stubs.c" <<'C'
/* Text search is not used by Paperito; its sources need the MuJS regexp engine, so they are left out. */
#include "mupdf/fitz.h"
int fz_is_unicode_whitespace(int c) { return c == 9 || c == 10 || c == 13 || c == 32 || c == 0xa0 || (c >= 0x2000 && c <= 0x200a) || c == 0x202f || c == 0x3000; }
static void off(fz_context *ctx) { fz_throw(ctx, FZ_ERROR_UNSUPPORTED, "search is not built in"); }
int fz_search_stext_page(fz_context *ctx, fz_stext_page *t, const char *n, int *m, fz_quad *q, int k) { off(ctx); return 0; }
int fz_search_stext_page_cb(fz_context *ctx, fz_stext_page *t, const char *n, fz_search_callback_fn *cb, void *o) { off(ctx); return 0; }
int fz_match_stext_page(fz_context *ctx, fz_stext_page *t, const char *n, int *m, fz_quad *q, int k, fz_search_options o) { off(ctx); return 0; }
int fz_match_stext_page_cb(fz_context *ctx, fz_stext_page *t, const char *n, fz_match_callback_fn *cb, void *o, fz_search_options p) { off(ctx); return 0; }
C
# newlib's <sys/types.h> defines "quad" as a macro, which hits a field name in MuPDF
for f in $(grep -rl 'quad' "$DST/source" --include=*.c); do
  l=$(grep -n '^#include' "$f" | tail -1 | cut -d: -f1); sed -i "${l}a #undef quad" "$f"; done
# newlib has no timegm()
sed -i 's|^#include "mupdf/pdf.h"|&\n#ifdef __XTENSA__\n#include <time.h>\ntime_t timegm(struct tm *t);\n#endif|' "$DST/source/pdf/pdf-parse.c"
cat >> "$DST/paperito_stubs.c" <<'C'
#ifdef __XTENSA__
#include <time.h>
time_t timegm(struct tm *t)
{
	int y = t->tm_year + 1900 - (t->tm_mon < 2), m = (t->tm_mon + 10) % 12;
	long long d = 365LL * y + y / 4 - y / 100 + y / 400 + (m * 306 + 5) / 10 + t->tm_mday - 1 - 719468 ;
	return d * 86400 + t->tm_hour * 3600 + t->tm_min * 60 + t->tm_sec;
}
#endif
C
# source list, taken from MuPDF's own Makelists
python3 - "$SRC/Makelists" "$DST" <<'P'
import re,sys,json,os,glob
mk=open(sys.argv[1]).read(); dst=sys.argv[2]
tp=[m.group(2) for m in re.finditer(r'^(FREETYPE|LIBJPEG|ZLIB|JBIG2DEC|OPENJPEG)_SRC \+= (\S+)',mk,re.M)]
skip={'encode-jpx.c','regexp.c','stext-search.c','harfbuzz.c','hyphen_all.c'}
src=[f'source/{d}/{os.path.basename(f)}' for d in('fitz','pdf') for f in sorted(glob.glob(f'{dst}/source/{d}/*.c')) if os.path.basename(f) not in skip]
fonts=[f'fonts/{os.path.basename(f)}' for f in sorted(glob.glob(dst+'/fonts/*.c'))]
allf=['paperito_stubs.c']+src+fonts+[f for f in tp if os.path.exists(os.path.join(dst,f))]
open(dst+'/sources.txt','w').write('\n'.join(allf)+'\n')
cfg={"PDF":1,"XPS":0,"SVG":0,"CBZ":0,"IMG":0,"HTML":0,"EPUB":0,"FB2":0,"MOBI":0,"TXT":0,"OFFICE":0,"OCR_OUTPUT":0,"ODT_OUTPUT":0,"DOCX_OUTPUT":0,"JPX":1,"BROTLI":0,"BARCODE":0,"JS":0,"ICC":0,"HTML_ENGINE":0}
defs=[f'-DFZ_ENABLE_{k}={v}' for k,v in cfg.items()]+['-DTOFU','-DTOFU_CJK','-DTOFU_CJK_EXT','-DTOFU_CJK_LANG','-DTOFU_EMOJI','-DTOFU_HISTORIC','-DTOFU_SYMBOL','-DTOFU_SIL','-DFZ_PLOTTERS_G=1','-DFZ_PLOTTERS_RGB=0','-DFZ_PLOTTERS_CMYK=0','-DFZ_PLOTTERS_N=1','-DFZ_ENABLE_SPOT_RENDERING=0']
build=['-DFT2_BUILD_LIBRARY','-DFT_CONFIG_MODULES_H=\\"slimftmodules.h\\"','-DFT_CONFIG_OPTIONS_H=\\"slimftoptions.h\\"','-DHAVE_STDINT_H','-DHAVE_UNISTD_H','-DOPJ_STATIC','-DOPJ_HAVE_INTTYPES_H','-DOPJ_HAVE_STDINT_H','-DMUTEX_pthread=0','-w','-Wno-incompatible-pointer-types']
incs=['-Iinclude','-Iscripts/freetype','-Iscripts/libjpeg','-Ithirdparty/freetype/include','-Ithirdparty/libjpeg','-Ithirdparty/zlib','-Ithirdparty/jbig2dec','-Ithirdparty/openjpeg/src/lib/openjp2']
open(dst+'/flags.txt','w').write('\n'.join(defs+build+incs)+'\n')
json.dump({"name":"mupdf","version":"1.27.2","license":"AGPL-3.0-or-later","frameworks":"*","platforms":"*",
 "build":{"includeDir":"include","srcDir":".","flags":defs+build+incs+['-O2'],"srcFilter":["-<*>"]+[f"+<{f}>" for f in allf]}},open(dst+'/library.json','w'),indent=1)
P

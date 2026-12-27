/* Text search is not used by Paperito; its sources need the MuJS regexp engine, so they are left out. */
#include "mupdf/fitz.h"
int fz_is_unicode_whitespace(int c) { return c == 9 || c == 10 || c == 13 || c == 32 || c == 0xa0 || (c >= 0x2000 && c <= 0x200a) || c == 0x202f || c == 0x3000; }
static void off(fz_context *ctx) { fz_throw(ctx, FZ_ERROR_UNSUPPORTED, "search is not built in"); }
int fz_search_stext_page(fz_context *ctx, fz_stext_page *t, const char *n, int *m, fz_quad *q, int k) { off(ctx); return 0; }
int fz_search_stext_page_cb(fz_context *ctx, fz_stext_page *t, const char *n, fz_search_callback_fn *cb, void *o) { off(ctx); return 0; }
int fz_match_stext_page(fz_context *ctx, fz_stext_page *t, const char *n, int *m, fz_quad *q, int k, fz_search_options o) { off(ctx); return 0; }
int fz_match_stext_page_cb(fz_context *ctx, fz_stext_page *t, const char *n, fz_match_callback_fn *cb, void *o, fz_search_options p) { off(ctx); return 0; }
#ifdef __XTENSA__
#include <time.h>
time_t timegm(struct tm *t)
{
	int y = t->tm_year + 1900 - (t->tm_mon < 2), m = (t->tm_mon + 10) % 12;
	long long d = 365LL * y + y / 4 - y / 100 + y / 400 + (m * 306 + 5) / 10 + t->tm_mday - 1 - 719468 ;
	return d * 86400 + t->tm_hour * 3600 + t->tm_min * 60 + t->tm_sec;
}
#endif

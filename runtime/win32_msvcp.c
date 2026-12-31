/* msvcp140 iostreams for char: streambuf, ios, istream, ostream and iostream with the MSVC x64
 * object layout. Guest classes (stringbuf, filebuf) derive from these, read their fields inline
 * and override their virtuals, so the pointers have to be real. */
#include "cpu64.h"
#include "runtime64.h"
#include "win32_common.h"
#include "win64_abi.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define REG(n, f) rt_register_shim((n), (f), NULL)

enum { SB_GFIRST = 0x08, SB_PFIRST = 0x10, SB_IGFIRST = 0x18, SB_IPFIRST = 0x20, SB_GNEXT = 0x28, SB_PNEXT = 0x30,
       SB_IGNEXT = 0x38, SB_IPNEXT = 0x40, SB_GCOUNT = 0x48, SB_PCOUNT = 0x4C, SB_IGCOUNT = 0x50, SB_IPCOUNT = 0x58,
       SB_LOCALE = 0x60 };
enum { VT_OVERFLOW = 3, VT_UNDERFLOW = 6, VT_UFLOW = 7, VT_XSGETN = 8, VT_XSPUTN = 9, VT_SEEKOFF = 10,
       VT_SEEKPOS = 11, VT_SYNC = 13, VT_COUNT = 15 };
enum { IOS_STDSTR = 0x08, IOS_STATE = 0x10, IOS_EXCEPT = 0x14, IOS_FLAGS = 0x18, IOS_PREC = 0x20, IOS_WIDE = 0x28,
       IOS_ARR = 0x30, IOS_CALLS = 0x38, IOS_LOCALE = 0x40, IOS_SB = 0x48, IOS_TIE = 0x50, IOS_FILL = 0x58, IOS_SIZE = 0x60 };
enum { ST_EOF = 1, ST_FAIL = 2, ST_BAD = 4 };
#define EOF32 0xFFFFFFFFU

static uint64_t g_facet_vt[8];      /* shared by the locale implementation and the codecvt facet */
static uint64_t g_sb_vt[VT_COUNT];
static uint64_t g_con_vt[VT_COUNT];
static uint64_t g_locimp[16];
static uint64_t g_codecvt[8];
static uint64_t g_locale[2];        /* std::locale: _Ptr at +8 */
static uint64_t g_codecvt_id;
static uint64_t g_raise_handler;
static const int32_t g_ostream_vbt[2] = {0, 0x10};
typedef struct { uint64_t vbptr, pad; uint8_t ios[IOS_SIZE]; uint8_t sb[0x70]; } ConStream;
static ConStream g_cout, g_cerr;

static uint64_t P(const void *p) { return (uint64_t)(uintptr_t)p; }

/* ---- streambuf ---- */
static void sb_own(uint64_t sb) {
    W64(sb + SB_IGFIRST, sb + SB_GFIRST); W64(sb + SB_IPFIRST, sb + SB_PFIRST);
    W64(sb + SB_IGNEXT, sb + SB_GNEXT);   W64(sb + SB_IPNEXT, sb + SB_PNEXT);
    W64(sb + SB_IGCOUNT, sb + SB_GCOUNT); W64(sb + SB_IPCOUNT, sb + SB_PCOUNT);
    W64(sb + SB_GFIRST, 0); W64(sb + SB_PFIRST, 0); W64(sb + SB_GNEXT, 0); W64(sb + SB_PNEXT, 0);
    W64(sb + SB_GCOUNT, 0);
}
static uint64_t sb_gptr(uint64_t sb) { return R64(R64(sb + SB_IGNEXT)); }
static uint64_t sb_pptr(uint64_t sb) { return R64(R64(sb + SB_IPNEXT)); }
static int32_t sb_gavail(uint64_t sb) { return sb_gptr(sb) ? (int32_t)R32(R64(sb + SB_IGCOUNT)) : 0; }
static int32_t sb_pavail(uint64_t sb) { return sb_pptr(sb) ? (int32_t)R32(R64(sb + SB_IPCOUNT)) : 0; }
static void sb_gbump(uint64_t sb, int32_t n) {
    uint64_t nx = R64(sb + SB_IGNEXT), ct = R64(sb + SB_IGCOUNT);
    W64(nx, R64(nx) + (uint64_t)(int64_t)n); W32(ct, R32(ct) - (uint32_t)n);
}
static void sb_pbump(uint64_t sb, int32_t n) {
    uint64_t nx = R64(sb + SB_IPNEXT), ct = R64(sb + SB_IPCOUNT);
    W64(nx, R64(nx) + (uint64_t)(int64_t)n); W32(ct, R32(ct) - (uint32_t)n);
}
static uint64_t sb_virt(CPU64 *c, uint64_t sb, int slot, uint64_t a, uint64_t b, uint64_t d, uint64_t e) {
    return rt_invoke_win64(c, R64(R64(sb) + (uint64_t)slot * 8), sb, a, b, d, e, 0);
}
static uint32_t sb_sputc(CPU64 *c, uint64_t sb, uint8_t ch) {
    if (sb_pavail(sb) > 0) { W8(sb_pptr(sb), ch); sb_pbump(sb, 1); return ch; }
    return (uint32_t)sb_virt(c, sb, VT_OVERFLOW, ch, 0, 0, 0);
}
static int64_t sb_sputn(CPU64 *c, uint64_t sb, const void *s, int64_t n) {
    return n > 0 ? (int64_t)sb_virt(c, sb, VT_XSPUTN, P(s), (uint64_t)n, 0, 0) : 0;
}

static void w_sb_ctor(CPU64 *c, void *ud) {
    (void)ud;
    uint64_t sb = c->rcx;
    W64(sb, P(g_sb_vt));
    sb_own(sb);
    W64(sb + SB_LOCALE, P(g_locale));
    c->rax = sb;
}
static void w_sb_init0(CPU64 *c, void *ud) { (void)ud; sb_own(c->rcx); }
static void w_sb_init6(CPU64 *c, void *ud) {
    (void)ud;
    uint64_t sb = c->rcx, gf = c->rdx, gn = c->r8, gc = c->r9;
    uint64_t pf = win64_arg_i(c, 4), pn = win64_arg_i(c, 5), pc = win64_arg_i(c, 6);
    if (!gf || !gn || !gc || !pf || !pn || !pc) { sb_own(sb); return; } /* host FILE has no guest-visible buffer */
    W64(sb + SB_IGFIRST, gf); W64(sb + SB_IGNEXT, gn); W64(sb + SB_IGCOUNT, gc);
    W64(sb + SB_IPFIRST, pf); W64(sb + SB_IPNEXT, pn); W64(sb + SB_IPCOUNT, pc);
}
static void w_sb_gninc(CPU64 *c, void *ud) { (void)ud; uint64_t p = sb_gptr(c->rcx); sb_gbump(c->rcx, 1); c->rax = p; }
static void w_sb_pninc(CPU64 *c, void *ud) { (void)ud; uint64_t p = sb_pptr(c->rcx); sb_pbump(c->rcx, 1); c->rax = p; }
static void w_sb_getloc(CPU64 *c, void *ud) {
    (void)ud;
    uint64_t l = R64(c->rcx + SB_LOCALE);
    if (!l) l = P(g_locale);
    W64(c->rdx, 0); W64(c->rdx + 8, R64(l + 8));
    c->rax = c->rdx;
}
static void w_sb_sputc(CPU64 *c, void *ud) { (void)ud; c->rax = sb_sputc(c, c->rcx, (uint8_t)c->rdx); }
static void w_sb_sputn(CPU64 *c, void *ud) { (void)ud; c->rax = sb_virt(c, c->rcx, VT_XSPUTN, c->rdx, c->r8, 0, 0); }
static void w_sb_xsputn(CPU64 *c, void *ud) {
    (void)ud;
    uint64_t sb = c->rcx, s = c->rdx;
    int64_t n = (int64_t)c->r8, left = n;
    while (left > 0) {
        int64_t room = sb_pavail(sb);
        if (room > 0) {
            if (room > left) room = left;
            memcpy((void *)(uintptr_t)sb_pptr(sb), (const void *)(uintptr_t)s, (size_t)room);
            sb_pbump(sb, (int32_t)room);
            s += (uint64_t)room; left -= room;
        } else if ((uint32_t)sb_virt(c, sb, VT_OVERFLOW, R8(s), 0, 0, 0) == EOF32) break;
        else { s++; left--; }
    }
    c->rax = (uint64_t)(n > 0 ? n - left : 0);
}
static void w_sb_xsgetn(CPU64 *c, void *ud) {
    (void)ud;
    uint64_t sb = c->rcx, d = c->rdx;
    int64_t n = (int64_t)c->r8, left = n;
    while (left > 0) {
        int64_t have = sb_gavail(sb);
        if (have > 0) {
            if (have > left) have = left;
            memcpy((void *)(uintptr_t)d, (const void *)(uintptr_t)sb_gptr(sb), (size_t)have);
            sb_gbump(sb, (int32_t)have);
            d += (uint64_t)have; left -= have;
        } else {
            uint32_t ch = (uint32_t)sb_virt(c, sb, VT_UFLOW, 0, 0, 0, 0);
            if (ch == EOF32) break;
            W8(d, (uint8_t)ch); d++; left--;
        }
    }
    c->rax = (uint64_t)(n > 0 ? n - left : 0);
}
static uint32_t sb_uflow(CPU64 *c, uint64_t sb) {
    if ((uint32_t)sb_virt(c, sb, VT_UNDERFLOW, 0, 0, 0, 0) == EOF32) return EOF32;
    uint32_t ch = R8(sb_gptr(sb));
    sb_gbump(sb, 1);
    return ch;
}
static uint32_t sb_sgetc(CPU64 *c, uint64_t sb) {
    return sb_gavail(sb) > 0 ? R8(sb_gptr(sb)) : (uint32_t)sb_virt(c, sb, VT_UNDERFLOW, 0, 0, 0, 0);
}
static uint32_t sb_sbumpc(CPU64 *c, uint64_t sb) {
    if (sb_gavail(sb) <= 0) return (uint32_t)sb_virt(c, sb, VT_UFLOW, 0, 0, 0, 0);
    uint32_t ch = R8(sb_gptr(sb));
    sb_gbump(sb, 1);
    return ch;
}
static void w_sb_uflow(CPU64 *c, void *ud)  { (void)ud; c->rax = sb_uflow(c, c->rcx); }
static void w_sb_sgetc(CPU64 *c, void *ud)  { (void)ud; c->rax = sb_sgetc(c, c->rcx); }
static void w_sb_sbumpc(CPU64 *c, void *ud) { (void)ud; c->rax = sb_sbumpc(c, c->rcx); }
static void w_sb_snextc(CPU64 *c, void *ud) {
    (void)ud;
    uint64_t sb = c->rcx;
    c->rax = sb_sbumpc(c, sb) == EOF32 ? EOF32 : sb_sgetc(c, sb);
}
static void w_ret_eof(CPU64 *c, void *ud) { (void)ud; c->rax = EOF32; }
static void w_ret0(CPU64 *c, void *ud) { (void)ud; c->rax = 0; }
static void w_ret1(CPU64 *c, void *ud) { (void)ud; c->rax = 1; }
static void w_this(CPU64 *c, void *ud) { (void)ud; c->rax = c->rcx; }
static void fpos_set(uint64_t p, int64_t off) { W64(p, (uint64_t)off); W64(p + 8, 0); W64(p + 16, 0); }
static void w_sb_seek_fail(CPU64 *c, void *ud) { (void)ud; fpos_set(c->rdx, -1); c->rax = c->rdx; }
static void w_sb_swap(CPU64 *c, void *ud) {
    (void)ud;
    uint64_t s[2] = {c->rcx, c->rdx}, v[2][4];
    uint32_t n[2][2];
    if (s[0] == s[1]) return;
    for (int i = 0; i < 2; i++) {
        v[i][0] = R64(R64(s[i] + SB_IGFIRST)); v[i][1] = R64(R64(s[i] + SB_IGNEXT));
        v[i][2] = R64(R64(s[i] + SB_IPFIRST)); v[i][3] = R64(R64(s[i] + SB_IPNEXT));
        n[i][0] = R32(R64(s[i] + SB_IGCOUNT)); n[i][1] = R32(R64(s[i] + SB_IPCOUNT));
    }
    for (int i = 0; i < 2; i++) {
        int o = !i;
        W64(R64(s[i] + SB_IGFIRST), v[o][0]); W64(R64(s[i] + SB_IGNEXT), v[o][1]);
        W64(R64(s[i] + SB_IPFIRST), v[o][2]); W64(R64(s[i] + SB_IPNEXT), v[o][3]);
        W32(R64(s[i] + SB_IGCOUNT), n[o][0]); W32(R64(s[i] + SB_IPCOUNT), n[o][1]);
    }
}
static void w_con_overflow(CPU64 *c, void *ud) { (void)ud; fputc((int)(uint8_t)c->rdx, stderr); c->rax = (uint8_t)c->rdx; }
static void w_con_xsputn(CPU64 *c, void *ud) {
    (void)ud;
    if ((int64_t)c->r8 > 0) fwrite((const void *)(uintptr_t)c->rdx, 1, (size_t)c->r8, stderr);
    c->rax = c->r8;
}

/* ---- ios ---- */
static uint64_t ios_of(uint64_t stream) { return stream + (uint64_t)(int64_t)(int32_t)R32(R64(stream) + 4); }
static void ios_clear(uint64_t ios, uint32_t st) {
    if (!R64(ios + IOS_SB)) st |= ST_BAD;
    st &= 0x17;
    W32(ios + IOS_STATE, st);
    if (st & R32(ios + IOS_EXCEPT)) fprintf(stderr, "x64-mac-recomp: iostream exception mask hit (state %u), not thrown\n", st);
}
static void ios_set(uint64_t ios, uint32_t st) { if (st) ios_clear(ios, R32(ios + IOS_STATE) | st); }
static void ios_init(uint64_t ios, uint64_t sb) {
    W64(ios + IOS_STDSTR, 0); W32(ios + IOS_EXCEPT, 0);
    W32(ios + IOS_FLAGS, 0x201); /* skipws | dec */
    W64(ios + IOS_PREC, 6); W64(ios + IOS_WIDE, 0); W64(ios + IOS_ARR, 0); W64(ios + IOS_CALLS, 0);
    W64(ios + IOS_LOCALE, P(g_locale));
    W64(ios + IOS_SB, sb); W64(ios + IOS_TIE, 0); W8(ios + IOS_FILL, ' ');
    ios_clear(ios, 0);
}
static void w_ios_setstate(CPU64 *c, void *ud) { (void)ud; ios_set(c->rcx, (uint32_t)c->rdx); }
static void w_ios_clear(CPU64 *c, void *ud) { (void)ud; ios_clear(c->rcx, (uint32_t)c->rdx); }
static void w_ios_rdbuf_set(CPU64 *c, void *ud) {
    (void)ud;
    c->rax = R64(c->rcx + IOS_SB);
    W64(c->rcx + IOS_SB, c->rdx);
    ios_clear(c->rcx, 0);
}

/* ---- istream / ostream ---- */
static void vbase_check(int most_derived, const char *what) {
    if (most_derived) fprintf(stderr, "x64-mac-recomp: %s built as a complete object, not supported\n", what);
}
static void w_istream_ctor(CPU64 *c, void *ud) { /* (sb, isstd, initvb) */
    (void)ud;
    vbase_check((int32_t)c->r9 != 0, "istream");
    W64(c->rcx + 8, 0);
    ios_init(ios_of(c->rcx), c->rdx);
    c->rax = c->rcx;
}
static void w_ostream_ctor(CPU64 *c, void *ud) { /* (sb, isstd, initvb) */
    (void)ud;
    vbase_check((int32_t)c->r9 != 0, "ostream");
    ios_init(ios_of(c->rcx), c->rdx);
    c->rax = c->rcx;
}
static void w_iostream_ctor(CPU64 *c, void *ud) { /* (sb, initvb) */
    (void)ud;
    vbase_check((int32_t)c->r8 != 0, "iostream");
    W64(c->rcx + 8, 0);
    ios_init(ios_of(c->rcx), c->rdx);
    c->rax = c->rcx;
}
static void w_iostream_swap(CPU64 *c, void *ud) {
    (void)ud;
    uint64_t a = c->rcx, b = c->rdx;
    if (a == b) return;
    uint64_t t = R64(a + 8); W64(a + 8, R64(b + 8)); W64(b + 8, t);
    uint64_t x = ios_of(a), y = ios_of(b);
    for (uint64_t o = IOS_STDSTR; o < IOS_SIZE; o += 8) {
        if (o == IOS_SB || o == IOS_STDSTR) continue; /* each stream keeps its own buffer */
        t = R64(x + o); W64(x + o, R64(y + o)); W64(y + o, t);
    }
}
static void ostream_text(CPU64 *c, uint64_t os, const char *s, int64_t n) {
    uint64_t ios = ios_of(os), sb = R64(ios + IOS_SB);
    if (R32(ios + IOS_STATE)) { ios_set(ios, ST_BAD); return; }
    int64_t pad = (int64_t)R64(ios + IOS_WIDE) - n;
    int left = (R32(ios + IOS_FLAGS) & 0x1C0) == 0x40, ok = 1;
    uint8_t fill = R8(ios + IOS_FILL);
    for (int64_t i = 0; ok && !left && i < pad; i++) ok = sb_sputc(c, sb, fill) != EOF32;
    ok = ok && sb_sputn(c, sb, s, n) == n;
    for (int64_t i = 0; ok && left && i < pad; i++) ok = sb_sputc(c, sb, fill) != EOF32;
    W64(ios + IOS_WIDE, 0);
    if (!ok) ios_set(ios, ST_BAD);
}
static void ostream_int(CPU64 *c, uint64_t v, int is_signed, int bits) {
    uint64_t os = c->rcx;
    uint32_t fl = R32(ios_of(os) + IOS_FLAGS);
    char b[40];
    int n;
    if (fl & 0xC00) {
        if (bits == 32) v = (uint32_t)v;
        const char *f = (fl & 0x800) ? ((fl & 4) ? ((fl & 8) ? "%#llX" : "%llX") : ((fl & 8) ? "%#llx" : "%llx"))
                                     : ((fl & 8) ? "%#llo" : "%llo");
        n = snprintf(b, sizeof(b), f, (unsigned long long)v);
    } else if (is_signed) n = snprintf(b, sizeof(b), (fl & 0x20) ? "%+lld" : "%lld", (long long)v);
    else n = snprintf(b, sizeof(b), "%llu", (unsigned long long)v);
    ostream_text(c, os, b, n);
    c->rax = os;
}
static void ostream_float(CPU64 *c, double v) {
    uint64_t os = c->rcx, ios = ios_of(os);
    uint32_t fl = R32(ios + IOS_FLAGS), ff = fl & 0x3000;
    int prec = (int)(int64_t)R64(ios + IOS_PREC), up = (fl & 4) != 0;
    char spec[12], b[512], *p = spec;
    *p++ = '%';
    if (fl & 0x20) *p++ = '+';
    if (fl & 0x10) *p++ = '#';
    if (ff != 0x3000) { *p++ = '.'; *p++ = '*'; }
    *p++ = ff == 0x2000 ? (up ? 'F' : 'f') : ff == 0x1000 ? (up ? 'E' : 'e') : ff == 0x3000 ? (up ? 'A' : 'a') : (up ? 'G' : 'g');
    *p = 0;
    if (prec < 0) prec = 6;
    if (prec > 100) prec = 100;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wformat-nonliteral"
    int n = ff == 0x3000 ? snprintf(b, sizeof(b), spec, v) : snprintf(b, sizeof(b), spec, prec, v);
#pragma clang diagnostic pop
    if (n >= (int)sizeof(b)) n = (int)sizeof(b) - 1;
    ostream_text(c, os, b, n);
    c->rax = os;
}
static void w_os_int(CPU64 *c, void *ud)  { (void)ud; ostream_int(c, (uint64_t)(int64_t)(int32_t)c->rdx, 1, 32); }
static void w_os_uint(CPU64 *c, void *ud) { (void)ud; ostream_int(c, (uint32_t)c->rdx, 0, 32); }
static void w_os_u64(CPU64 *c, void *ud)  { (void)ud; ostream_int(c, c->rdx, 0, 64); }
static void w_os_dbl(CPU64 *c, void *ud)  { (void)ud; ostream_float(c, win64_arg_d(c, 1)); }
static void w_os_flt(CPU64 *c, void *ud)  { (void)ud; ostream_float(c, (double)win64_arg_f(c, 1)); }
static void w_os_manip(CPU64 *c, void *ud) { (void)ud; c->rax = rt_invoke_win64(c, c->rdx, c->rcx, 0, 0, 0, 0, 0); }
static void w_os_manip_ios(CPU64 *c, void *ud) {
    (void)ud;
    uint64_t os = c->rcx;
    rt_invoke_win64(c, c->rdx, ios_of(os), 0, 0, 0, 0, 0);
    c->rax = os;
}
static void w_os_write(CPU64 *c, void *ud) {
    (void)ud;
    uint64_t os = c->rcx, ios = ios_of(os);
    int64_t n = (int64_t)c->r8;
    if (R32(ios + IOS_STATE)) ios_set(ios, ST_BAD);
    else if (n > 0 && sb_sputn(c, R64(ios + IOS_SB), (const void *)(uintptr_t)c->rdx, n) != n) ios_set(ios, ST_BAD);
    c->rax = os;
}
static void w_os_put(CPU64 *c, void *ud) {
    (void)ud;
    uint64_t os = c->rcx, ios = ios_of(os);
    if (R32(ios + IOS_STATE) || sb_sputc(c, R64(ios + IOS_SB), (uint8_t)c->rdx) == EOF32) ios_set(ios, ST_BAD);
    c->rax = os;
}
static void os_flush(CPU64 *c, uint64_t os) {
    uint64_t ios = ios_of(os), sb = R64(ios + IOS_SB);
    if (sb && !R32(ios + IOS_STATE) && (uint32_t)sb_virt(c, sb, VT_SYNC, 0, 0, 0, 0) == EOF32) ios_set(ios, ST_BAD);
}
static void w_os_flush(CPU64 *c, void *ud) { (void)ud; uint64_t os = c->rcx; os_flush(c, os); c->rax = os; }
static void w_os_osfx(CPU64 *c, void *ud) { (void)ud; if (R32(ios_of(c->rcx) + IOS_FLAGS) & 2) os_flush(c, c->rcx); }
static void w_os_tellp(CPU64 *c, void *ud) {
    (void)ud;
    uint64_t ios = ios_of(c->rcx), ret = c->rdx;
    if (R32(ios + IOS_STATE) & (ST_FAIL | ST_BAD)) fpos_set(ret, -1);
    else sb_virt(c, R64(ios + IOS_SB), VT_SEEKOFF, ret, 0, 1 /* cur */, 2 /* out */);
    c->rax = ret;
}
static void w_os_seekp(CPU64 *c, void *ud) {
    (void)ud;
    uint64_t os = c->rcx, ios = ios_of(os), pos[3], ret[3] = {0, 0, 0};
    memcpy(pos, (const void *)(uintptr_t)c->rdx, sizeof(pos));
    if (!(R32(ios + IOS_STATE) & (ST_FAIL | ST_BAD))) {
        sb_virt(c, R64(ios + IOS_SB), VT_SEEKPOS, P(ret), P(pos), 2, 0);
        if ((int64_t)ret[0] == -1) ios_set(ios, ST_FAIL);
    }
    c->rax = os;
}
static void w_is_ipfx(CPU64 *c, void *ud) { /* (noskip) */
    (void)ud;
    uint64_t is = c->rcx, ios = ios_of(is), sb = R64(ios + IOS_SB);
    int noskip = (uint8_t)c->rdx != 0;
    if (R32(ios + IOS_STATE)) { ios_set(ios, ST_FAIL); c->rax = 0; return; }
    if (!noskip && (R32(ios + IOS_FLAGS) & 1)) {
        uint32_t ch = sb_sgetc(c, sb);
        while (ch == ' ' || (ch >= 9 && ch <= 13)) { sb_sbumpc(c, sb); ch = sb_sgetc(c, sb); }
        if (ch == EOF32) { ios_set(ios, ST_EOF | ST_FAIL); c->rax = 0; return; }
    }
    c->rax = 1;
}
static void w_is_read(CPU64 *c, void *ud) {
    (void)ud;
    uint64_t is = c->rcx, ios = ios_of(is);
    int64_t n = (int64_t)c->r8, got = 0;
    W64(is + 8, 0);
    if (R32(ios + IOS_STATE)) ios_set(ios, ST_FAIL);
    else {
        if (n > 0) got = (int64_t)sb_virt(c, R64(ios + IOS_SB), VT_XSGETN, c->rdx, (uint64_t)n, 0, 0);
        W64(is + 8, (uint64_t)got);
        if (got != n) ios_set(ios, ST_EOF | ST_FAIL);
    }
    c->rax = is;
}

/* ---- locale, files, maths ---- */
static void w_getgloballocale(CPU64 *c, void *ud) { (void)ud; c->rax = P(g_locimp); }
static void w_getcat(CPU64 *c, void *ud) {
    (void)ud;
    if (c->rcx && !R64(c->rcx)) W64(c->rcx, P(g_codecvt));
    c->rax = 2; /* LC_CTYPE */
}
static void w_cvt_noconv(CPU64 *c, void *ud) { (void)ud; c->rax = 3; }
static void w_fiopen(CPU64 *c, void *ud) {
    (void)ud;
    static const struct { int m; const char *s; } modes[] = {
        {1, "rb"}, {2, "wb"}, {2 | 0x10, "wb"}, {8, "ab"}, {2 | 8, "ab"},
        {1 | 2, "r+b"}, {1 | 2 | 0x10, "w+b"}, {1 | 8, "a+b"}, {1 | 2 | 8, "a+b"}};
    int mode = (int)c->rdx, key = mode & (1 | 2 | 8 | 0x10);
    char px[1024];
    c->rax = 0;
    if (!c->rcx) return;
    win32_path_to_posix((const char *)(uintptr_t)c->rcx, px, sizeof(px));
    for (size_t i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
        if (modes[i].m != key) continue;
        FILE *f = fopen(px, modes[i].s);
        if (f && (mode & 4)) fseek(f, 0, SEEK_END);
        c->rax = P(f);
        return;
    }
}
static void w_fexp(CPU64 *c, void *ud) { /* short _FExp(float *x, float y, short e): *x = y * exp(*x) * 2^e */
    (void)ud;
    float *x = (float *)(uintptr_t)c->rcx;
    float r = (float)ldexp((double)win64_arg_f(c, 1) * exp((double)*x), (int16_t)c->r8);
    *x = r;
    c->rax = (uint16_t)(int16_t)(isnan(r) ? 2 : isinf(r) ? 1 : r == 0.0f ? 0 : -1);
}

static uint64_t thunk(const char *n, RTShimFn f) { return rt_alloc_dynamic_thunk(n, f, NULL); }
static void con_stream(ConStream *s) {
    s->vbptr = P(g_ostream_vbt);
    uint64_t sb = P(s->sb);
    W64(sb, P(g_con_vt));
    sb_own(sb);
    W64(sb + SB_LOCALE, P(g_locale));
    ios_init(P(s->ios), sb);
}
/* Vtables need the dispatch table, so this runs once shims can be allocated. */
static void msvcp_init_objects(void) {
    g_facet_vt[0] = thunk("std::facet::~facet", w_this);
    g_facet_vt[1] = thunk("std::facet::_Incref", w_ret0);
    g_facet_vt[2] = thunk("std::facet::_Decref", w_ret0);
    g_facet_vt[3] = thunk("std::codecvt::do_always_noconv", w_ret1);
    for (int i = 4; i < 7; i++) g_facet_vt[i] = thunk("std::codecvt::do_noconv", w_cvt_noconv);
    g_facet_vt[7] = g_facet_vt[1];
    g_locimp[0] = g_codecvt[0] = P(g_facet_vt);
    W32(P(g_locimp) + 8, 1); W32(P(g_codecvt) + 8, 1);
    g_locale[1] = P(g_locimp);

    uint64_t nop = g_facet_vt[1], eof = thunk("std::streambuf::eof", w_ret_eof);
    g_sb_vt[0] = g_facet_vt[0]; g_sb_vt[1] = g_sb_vt[2] = nop;
    g_sb_vt[3] = g_sb_vt[4] = eof; g_sb_vt[5] = nop; g_sb_vt[6] = eof;
    g_sb_vt[7] = thunk("std::streambuf::uflow", w_sb_uflow);
    g_sb_vt[8] = thunk("std::streambuf::xsgetn", w_sb_xsgetn);
    g_sb_vt[9] = thunk("std::streambuf::xsputn", w_sb_xsputn);
    g_sb_vt[10] = g_sb_vt[11] = thunk("std::streambuf::seek", w_sb_seek_fail);
    g_sb_vt[12] = g_facet_vt[0]; g_sb_vt[13] = g_sb_vt[14] = nop;
    memcpy(g_con_vt, g_sb_vt, sizeof(g_con_vt));
    g_con_vt[VT_OVERFLOW] = thunk("std::cerr::overflow", w_con_overflow);
    g_con_vt[VT_XSPUTN] = thunk("std::cerr::xsputn", w_con_xsputn);
    con_stream(&g_cout);
    con_stream(&g_cerr);
}

/* Address a guest should see for an msvcp140 data export, or 0 if the name is not one. */
uint64_t win32_msvcp_data_export(const char *n) {
    if (!strcmp(n, "?cout@std@@3V?$basic_ostream@DU?$char_traits@D@std@@@1@A")) return P(&g_cout);
    if (!strcmp(n, "?cerr@std@@3V?$basic_ostream@DU?$char_traits@D@std@@@1@A")) return P(&g_cerr);
    if (!strcmp(n, "?id@?$codecvt@DDU_Mbstatet@@@std@@2V0locale@2@A")) return P(&g_codecvt_id);
    if (!strcmp(n, "?_Raise_handler@std@@3P6AXAEBVexception@stdext@@@ZEA")) return P(&g_raise_handler);
    return 0;
}

#define SB "@?$basic_streambuf@DU?$char_traits@D@std@@@std@@"
#define IO "@?$basic_ios@DU?$char_traits@D@std@@@std@@"
#define IS "@?$basic_istream@DU?$char_traits@D@std@@@std@@"
#define OS "@?$basic_ostream@DU?$char_traits@D@std@@@std@@"
#define SBP "PEAV?$basic_streambuf@DU?$char_traits@D@std@@@1@"
extern void (*g_rt_dispatch_ready)(void);
void rt_register_win32_msvcp(void) {
    g_rt_dispatch_ready = msvcp_init_objects;
    REG("??0?$basic_streambuf@DU?$char_traits@D@std@@@std@@IEAA@XZ", w_sb_ctor);
    REG("??1?$basic_streambuf@DU?$char_traits@D@std@@@std@@UEAA@XZ", w_ret0);
    REG("?_Init" SB "IEAAXXZ", w_sb_init0);
    REG("?_Init" SB "IEAAXPEAPEAD0PEAH001@Z", w_sb_init6);
    REG("?_Gninc" SB "IEAAPEADXZ", w_sb_gninc);
    REG("?_Pninc" SB "IEAAPEADXZ", w_sb_pninc);
    REG("?getloc" SB "QEBA?AVlocale@2@XZ", w_sb_getloc);
    REG("?sputc" SB "QEAAHD@Z", w_sb_sputc);
    REG("?sputn" SB "QEAA_JPEBD_J@Z", w_sb_sputn);
    REG("?sgetc" SB "QEAAHXZ", w_sb_sgetc);
    REG("?sbumpc" SB "QEAAHXZ", w_sb_sbumpc);
    REG("?snextc" SB "QEAAHXZ", w_sb_snextc);
    REG("?swap" SB "IEAAXAEAV12@@Z", w_sb_swap);
    REG("?_Lock" SB "UEAAXXZ", w_ret0);
    REG("?_Unlock" SB "UEAAXXZ", w_ret0);
    REG("?uflow" SB "MEAAHXZ", w_sb_uflow);
    REG("?xsgetn" SB "MEAA_JPEAD_J@Z", w_sb_xsgetn);
    REG("?xsputn" SB "MEAA_JPEBD_J@Z", w_sb_xsputn);
    REG("?showmanyc" SB "MEAA_JXZ", w_ret0);
    REG("?sync" SB "MEAAHXZ", w_ret0);
    REG("?setbuf" SB "MEAAPEAV12@PEAD_J@Z", w_this);
    REG("?imbue" SB "MEAAXAEBVlocale@2@@Z", w_ret0);

    REG("??0?$basic_ios@DU?$char_traits@D@std@@@std@@IEAA@XZ", w_this);
    REG("??1?$basic_ios@DU?$char_traits@D@std@@@std@@UEAA@XZ", w_ret0);
    REG("?setstate" IO "QEAAXH_N@Z", w_ios_setstate);
    REG("?clear" IO "QEAAXH_N@Z", w_ios_clear);
    REG("?rdbuf" IO "QEAAPEAV?$basic_streambuf@DU?$char_traits@D@std@@@2@PEAV32@@Z", w_ios_rdbuf_set);

    REG("??0?$basic_istream@DU?$char_traits@D@std@@@std@@QEAA@" SBP "_N@Z", w_istream_ctor);
    REG("??1?$basic_istream@DU?$char_traits@D@std@@@std@@UEAA@XZ", w_ret0);
    REG("?_Ipfx" IS "QEAA_N_N@Z", w_is_ipfx);
    REG("?read" IS "QEAAAEAV12@PEAD_J@Z", w_is_read);

    REG("??0?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAA@" SBP "_N@Z", w_ostream_ctor);
    REG("??1?$basic_ostream@DU?$char_traits@D@std@@@std@@UEAA@XZ", w_ret0);
    REG("??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@H@Z", w_os_int);
    REG("??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@I@Z", w_os_uint);
    REG("??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@_K@Z", w_os_u64);
    REG("??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@M@Z", w_os_flt);
    REG("??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@N@Z", w_os_dbl);
    REG("??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@P6AAEAV01@AEAV01@@Z@Z", w_os_manip);
    REG("??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@P6AAEAVios_base@1@AEAV21@@Z@Z", w_os_manip_ios);
    REG("?write" OS "QEAAAEAV12@PEBD_J@Z", w_os_write);
    REG("?put" OS "QEAAAEAV12@D@Z", w_os_put);
    REG("?flush" OS "QEAAAEAV12@XZ", w_os_flush);
    REG("?_Osfx" OS "QEAAXXZ", w_os_osfx);
    REG("?tellp" OS "QEAA?AV?$fpos@U_Mbstatet@@@2@XZ", w_os_tellp);
    REG("?seekp" OS "QEAAAEAV12@V?$fpos@U_Mbstatet@@@2@@Z", w_os_seekp);

    REG("??0?$basic_iostream@DU?$char_traits@D@std@@@std@@QEAA@" SBP "@Z", w_iostream_ctor);
    REG("??1?$basic_iostream@DU?$char_traits@D@std@@@std@@UEAA@XZ", w_ret0);
    REG("?swap@?$basic_iostream@DU?$char_traits@D@std@@@std@@IEAAXAEAV12@@Z", w_iostream_swap);

    REG("?_Getgloballocale@locale@std@@CAPEAV_Locimp@12@XZ", w_getgloballocale);
    REG("?_Init@locale@std@@CAPEAV_Locimp@12@_N@Z", w_getgloballocale);
    REG("?_Getcat@?$codecvt@DDU_Mbstatet@@@std@@SA_KPEAPEBVfacet@locale@2@PEBV42@@Z", w_getcat);
    REG("?in@?$codecvt@DDU_Mbstatet@@@std@@QEBAHAEAU_Mbstatet@@PEBD1AEAPEBDPEAD3AEAPEAD@Z", w_cvt_noconv);
    REG("?out@?$codecvt@DDU_Mbstatet@@@std@@QEBAHAEAU_Mbstatet@@PEBD1AEAPEBDPEAD3AEAPEAD@Z", w_cvt_noconv);
    REG("?unshift@?$codecvt@DDU_Mbstatet@@@std@@QEBAHAEAU_Mbstatet@@PEAD1AEAPEAD@Z", w_cvt_noconv);
    REG("?_Fiopen@std@@YAPEAU_iobuf@@PEBDHH@Z", w_fiopen);
    REG("_FExp", w_fexp);
}

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

#include "bh.h"

#ifndef INVALID_FILE_ATTRIBUTES
#define INVALID_FILE_ATTRIBUTES ((DWORD)0xFFFFFFFFUL)
#endif

/* ---------------------------------------------------------------------- */
/* string / path helpers                                                  */
/* ---------------------------------------------------------------------- */

void bh_copy(char *dst, size_t cap, const char *src)
{
    size_t i;
    if (cap == 0) return;
    if (!src) src = "";
    i = 0;
    while (i + 1 < cap && src[i]) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

void bh_cat(char *dst, size_t cap, const char *src)
{
    size_t n;
    if (cap == 0) return;
    n = strlen(dst);
    if (n >= cap) return;
    bh_copy(dst + n, cap - n, src);
}

int bh_stricmp(const char *a, const char *b)
{
    unsigned char ca, cb;
    for (;;) {
        ca = (unsigned char)*a++;
        cb = (unsigned char)*b++;
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
        if (ca != cb) return (int)ca - (int)cb;
        if (ca == 0) return 0;
    }
}

const char *bh_basename(const char *path)
{
    const char *p, *last;
    if (!path) return "";
    last = path;
    for (p = path; *p; ++p) {
        if (*p == '\\' || *p == '/' || *p == ':') last = p + 1;
    }
    return last;
}

int bh_has_wildcards(const char *s)
{
    while (*s) {
        if (*s == '*' || *s == '?') return 1;
        ++s;
    }
    return 0;
}

static int bh_char_eq(char a, char b)
{
    unsigned char ca, cb;
    if ((a == '/' || a == '\\') && (b == '/' || b == '\\')) return 1;
    ca = (unsigned char)a;
    cb = (unsigned char)b;
    if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
    if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
    return ca == cb;
}

int bh_wild_match(const char *pattern, const char *name)
{
    const char *p, *n;
    if (!pattern || !name) return 0;
    if (bh_stricmp(pattern, "*.*") == 0 || strcmp(pattern, "*") == 0) return 1;
    p = pattern;
    n = name;
    while (*n) {
        if (*p == '*') {
            while (*p == '*') ++p;
            if (*p == '\0') return 1;
            while (*n) {
                if (bh_wild_match(p, n)) return 1;
                ++n;
            }
            return 0;
        } else if (*p == '?' || (*p && bh_char_eq(*p, *n))) {
            ++p;
            ++n;
        } else {
            return 0;
        }
    }
    while (*p == '*') ++p;
    return *p == '\0';
}

void bh_slashes_to_forward(char *s)
{
    while (*s) {
        if (*s == '\\') *s = '/';
        ++s;
    }
}

void bh_slashes_to_back(char *s)
{
    while (*s) {
        if (*s == '/') *s = '\\';
        ++s;
    }
}

int bh_get_cwd(char *buf, size_t cap)
{
    DWORD n;
    if (cap == 0) return 0;
    n = GetCurrentDirectoryA((DWORD)cap, buf);
    if (n == 0 || n >= (DWORD)cap) {
        bh_copy(buf, cap, ".");
        return 0;
    }
    return 1;
}

int bh_file_exists(const char *path)
{
    DWORD a;
    a = GetFileAttributesA(path);
    if (a == INVALID_FILE_ATTRIBUTES) return 0;
    if (a & FILE_ATTRIBUTE_DIRECTORY) return 0;
    return 1;
}

int bh_file_info(const char *path, bh_u32 *size, bh_u16 *dtime,
                 bh_u16 *ddate, bh_u16 *attr)
{
    WIN32_FIND_DATAA fd;
    HANDLE h;
    FILETIME localft;
    WORD ftime, fdate;

    h = FindFirstFileA(path, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    FindClose(h);

    if (size) *size = (bh_u32)fd.nFileSizeLow;
    if (attr) *attr = (bh_u16)(fd.dwFileAttributes & 0xFFFFu);
    ftime = 0;
    fdate = 0;
    if (FileTimeToLocalFileTime(&fd.ftLastWriteTime, &localft)) {
        if (!FileTimeToDosDateTime(&localft, &fdate, &ftime)) {
            ftime = 0;
            fdate = 0;
        }
    }
    if (dtime) *dtime = (bh_u16)ftime;
    if (ddate) *ddate = (bh_u16)fdate;
    return 1;
}

int bh_create_dir(const char *path)
{
    char tmp[4096];
    size_t i, n;
    char sep;
    DWORD err, a;

    if (!path || !*path) return 1;
    bh_copy(tmp, sizeof(tmp), path);
    n = strlen(tmp);
    while (n > 1 && (tmp[n - 1] == '\\' || tmp[n - 1] == '/')) {
        tmp[--n] = '\0';
    }
    if (n == 0) return 1;
    if (n == 2 && tmp[1] == ':') return 1;

    for (i = 0; i < n; ++i) {
        if (tmp[i] == '\\' || tmp[i] == '/') {
            sep = tmp[i];
            if (i == 0) continue;
            if (i == 2 && tmp[1] == ':') continue;
            tmp[i] = '\0';
            if (!CreateDirectoryA(tmp, NULL)) {
                err = GetLastError();
                if (err != ERROR_ALREADY_EXISTS) {
                    a = GetFileAttributesA(tmp);
                    if (a == INVALID_FILE_ATTRIBUTES ||
                        !(a & FILE_ATTRIBUTE_DIRECTORY)) {
                        tmp[i] = sep;
                        return 0;
                    }
                }
            }
            tmp[i] = sep;
        }
    }
    if (!CreateDirectoryA(tmp, NULL)) {
        err = GetLastError();
        if (err != ERROR_ALREADY_EXISTS) {
            a = GetFileAttributesA(tmp);
            if (a == INVALID_FILE_ATTRIBUTES ||
                !(a & FILE_ATTRIBUTE_DIRECTORY)) return 0;
        }
    }
    return 1;
}

int bh_create_parent_dirs(const char *filepath)
{
    char tmp[4096];
    size_t i, n;
    if (!filepath) return 0;
    bh_copy(tmp, sizeof(tmp), filepath);
    n = strlen(tmp);
    for (i = n; i > 0; --i) {
        if (tmp[i - 1] == '\\' || tmp[i - 1] == '/') {
            if (i == 1) return 1;
            tmp[i - 1] = '\0';
            if (strlen(tmp) == 2 && tmp[1] == ':') return 1;
            return bh_create_dir(tmp);
        }
    }
    return 1;
}

void bh_sanitize_name(const char *stored, int keep_dirs,
                      char *out, size_t cap)
{
    const char *p, *last, *start;
    size_t clen;
    char comp[1024];
    int first;

    if (cap == 0) return;
    out[0] = '\0';
    if (!stored) return;
    p = stored;
    if (p[0] && p[1] == ':') p += 2;
    if (!keep_dirs) {
        last = p;
        for (start = p; *start; ++start) {
            if (*start == '\\' || *start == '/') last = start + 1;
        }
        bh_copy(out, cap, last);
        return;
    }
    while (*p == '\\' || *p == '/') ++p;
    first = 1;
    while (*p) {
        clen = 0;
        while (*p && *p != '\\' && *p != '/') {
            if (clen + 1 < sizeof(comp)) comp[clen++] = *p;
            ++p;
        }
        comp[clen] = '\0';
        while (*p == '\\' || *p == '/') ++p;
        if (clen == 0 || strcmp(comp, ".") == 0 || strcmp(comp, "..") == 0) {
            continue;
        }
        if (!first) bh_cat(out, cap, "\\");
        bh_cat(out, cap, comp);
        first = 0;
    }
    if (out[0] == '\0') bh_copy(out, cap, "_");
}

/* ---------------------------------------------------------------------- */
/* CRC32 / PKZIP crypto                                                   */
/* ---------------------------------------------------------------------- */

static bh_u32 bh_crc_table[256];
static int bh_crc_table_ready = 0;

void bh_crc32_init(void)
{
    bh_u32 c;
    int i, k;
    if (bh_crc_table_ready) return;
    for (i = 0; i < 256; ++i) {
        c = (bh_u32)i;
        for (k = 0; k < 8; ++k) {
            if (c & 1u) c = (c >> 1) ^ 0xEDB88320UL;
            else c >>= 1;
        }
        bh_crc_table[i] = c;
    }
    bh_crc_table_ready = 1;
}

bh_u32 bh_crypt_crc_update(bh_u32 crc, bh_u8 b)
{
    if (!bh_crc_table_ready) bh_crc32_init();
    return (crc >> 8) ^ bh_crc_table[(crc ^ (bh_u32)b) & 0xFFu];
}

bh_u32 bh_crc32_update(bh_u32 crc, const bh_u8 *buf, size_t len)
{
    size_t i;
    bh_u32 c;
    if (!bh_crc_table_ready) bh_crc32_init();
    c = crc ^ 0xFFFFFFFFUL;
    for (i = 0; i < len; ++i) {
        c = (c >> 8) ^ bh_crc_table[(c ^ (bh_u32)buf[i]) & 0xFFu];
    }
    return c ^ 0xFFFFFFFFUL;
}

bh_u32 bh_crc32(const bh_u8 *buf, size_t len)
{
    return bh_crc32_update(0, buf, len);
}

void bh_crypt_init(BhCrypt *c, const char *password)
{
    const unsigned char *p;
    if (!bh_crc_table_ready) bh_crc32_init();
    c->k0 = 305419896UL;
    c->k1 = 591751049UL;
    c->k2 = 878082192UL;
    if (!password) return;
    p = (const unsigned char *)password;
    while (*p) {
        bh_crypt_update(c, *p++);
    }
}

bh_u8 bh_crypt_stream_byte(BhCrypt *c)
{
    bh_u32 temp;
    temp = (c->k2 | 2u) & 0xFFFFu;
    return (bh_u8)(((temp * (temp ^ 1u)) >> 8) & 0xFFu);
}

void bh_crypt_update(BhCrypt *c, bh_u8 plain)
{
    c->k0 = bh_crypt_crc_update(c->k0, plain);
    c->k1 += (c->k0 & 0xFFu);
    c->k1 = 134775813UL * c->k1 + 1UL;
    c->k2 = bh_crypt_crc_update(c->k2, (bh_u8)(c->k1 >> 24));
}

void bh_crypt_decrypt(BhCrypt *c, bh_u8 *buf, size_t len)
{
    size_t i;
    bh_u8 p;
    for (i = 0; i < len; ++i) {
        p = (bh_u8)(buf[i] ^ bh_crypt_stream_byte(c));
        bh_crypt_update(c, p);
        buf[i] = p;
    }
}

void bh_crypt_encrypt(BhCrypt *c, bh_u8 *buf, size_t len)
{
    size_t i;
    bh_u8 p;
    for (i = 0; i < len; ++i) {
        p = buf[i];
        buf[i] = (bh_u8)(p ^ bh_crypt_stream_byte(c));
        bh_crypt_update(c, p);
    }
}

static bh_u32 bh_rng_state = 1;

void bh_random_seed(bh_u32 seed)
{
    if (seed == 0) seed = 1;
    bh_rng_state = seed;
}

bh_u8 bh_random_byte(void)
{
    bh_rng_state = 134775813UL * bh_rng_state + 1UL;
    return (bh_u8)((bh_rng_state >> 16) & 0xFFu);
}

/* ---------------------------------------------------------------------- */
/* DOS date / time                                                        */
/* ---------------------------------------------------------------------- */

void bh_dos_now(bh_u16 *dtime, bh_u16 *ddate)
{
    SYSTEMTIME st;
    int year;
    GetLocalTime(&st);
    year = (int)st.wYear;
    if (year < 1980) year = 1980;
    if (year > 2107) year = 2107;
    if (dtime) {
        *dtime = (bh_u16)(((st.wHour & 31) << 11) |
                          ((st.wMinute & 63) << 5) |
                          ((st.wSecond / 2) & 31));
    }
    if (ddate) {
        *ddate = (bh_u16)((((year - 1980) & 127) << 9) |
                          ((st.wMonth & 15) << 5) |
                          (st.wDay & 31));
    }
}

void bh_dos_format(bh_u16 dtime, bh_u16 ddate,
                   char *datebuf, size_t datecap,
                   char *timebuf, size_t timecap)
{
    static const char *months[12] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    int day, mon, year, hour, min, sec;
    day = ddate & 31;
    mon = (ddate >> 5) & 15;
    year = ((ddate >> 9) & 127) + 1980;
    hour = (dtime >> 11) & 31;
    min = (dtime >> 5) & 63;
    sec = (dtime & 31) * 2;
    if (mon < 1) mon = 1;
    if (mon > 12) mon = 12;
    sprintf(datebuf, "%02d %s %02d", day, months[mon - 1], year % 100);
    sprintf(timebuf, "%02d:%02d:%02d", hour, min, sec);
    (void)datecap;
    (void)timecap;
}

int bh_dos_compare(bh_u16 t1, bh_u16 d1, bh_u16 t2, bh_u16 d2)
{
    bh_u32 a, b;
    a = ((bh_u32)d1 << 16) | (bh_u32)t1;
    b = ((bh_u32)d2 << 16) | (bh_u32)t2;
    if (a < b) return -1;
    if (a > b) return 1;
    return 0;
}

void bh_set_file_time_attr(const char *path, bh_u16 dtime, bh_u16 ddate,
                           bh_u16 attr)
{
    FILETIME localft, ft;
    HANDLE h;
    if (dtime || ddate) {
        if (DosDateTimeToFileTime(ddate, dtime, &localft)) {
            if (LocalFileTimeToFileTime(&localft, &ft)) {
                h = CreateFileA(path, GENERIC_WRITE,
                                FILE_SHARE_READ | FILE_SHARE_WRITE,
                                NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                                NULL);
                if (h != INVALID_HANDLE_VALUE) {
                    SetFileTime(h, &ft, &ft, &ft);
                    CloseHandle(h);
                }
            }
        }
    }
    if (attr) {
        DWORD a;
        a = (DWORD)(attr & 0xFFFFu);
        /* Do not try to set directory bit on a file. */
        a &= ~FILE_ATTRIBUTE_DIRECTORY;
        SetFileAttributesA(path, a);
    }
}

/* ---------------------------------------------------------------------- */
/* little endian load/store                                               */
/* ---------------------------------------------------------------------- */

bh_u16 bh_get16(const bh_u8 *p)
{
    return (bh_u16)((bh_u16)p[0] | ((bh_u16)p[1] << 8));
}

bh_u32 bh_get32(const bh_u8 *p)
{
    return ((bh_u32)p[0]) |
           (((bh_u32)p[1]) << 8) |
           (((bh_u32)p[2]) << 16) |
           (((bh_u32)p[3]) << 24);
}

void bh_put16(bh_u8 *p, bh_u16 v)
{
    p[0] = (bh_u8)(v & 0xFFu);
    p[1] = (bh_u8)((v >> 8) & 0xFFu);
}

void bh_put32(bh_u8 *p, bh_u32 v)
{
    p[0] = (bh_u8)(v & 0xFFu);
    p[1] = (bh_u8)((v >> 8) & 0xFFu);
    p[2] = (bh_u8)((v >> 16) & 0xFFu);
    p[3] = (bh_u8)((v >> 24) & 0xFFu);
}

/* ---------------------------------------------------------------------- */
/* raw DEFLATE decoder                                                    */
/* ---------------------------------------------------------------------- */

typedef struct {
    const bh_u8 *in;
    bh_u32 len;
    bh_u32 pos;
    bh_u32 bitbuf;
    int bitcnt;
} BhBitReader;

typedef struct {
    int counts[16];
    int firstcode[16];
    int firstsym[16];
    int symbols[288];
    int maxbits;
} BhHuff;

static int bh_br_bits(BhBitReader *br, int n, bh_u32 *out)
{
    bh_u32 v;
    int i;
    v = 0;
    for (i = 0; i < n; ++i) {
        if (br->bitcnt == 0) {
            if (br->pos >= br->len) return 0;
            br->bitbuf = br->in[br->pos++];
            br->bitcnt = 8;
        }
        v |= (br->bitbuf & 1u) << i;
        br->bitbuf >>= 1;
        br->bitcnt--;
    }
    *out = v;
    return 1;
}

static int bh_huff_build(BhHuff *h, const bh_u8 *lengths, int n)
{
    int i, len, code, idx;
    for (i = 0; i < 16; ++i) {
        h->counts[i] = 0;
        h->firstcode[i] = 0;
        h->firstsym[i] = 0;
    }
    h->maxbits = 0;
    for (i = 0; i < n; ++i) {
        len = lengths[i];
        if (len < 0 || len > 15) return 0;
        h->counts[len]++;
        if (len > h->maxbits) h->maxbits = len;
    }
    h->counts[0] = 0;
    code = 0;
    idx = 0;
    for (len = 1; len <= 15; ++len) {
        code = (code + h->counts[len - 1]) << 1;
        h->firstcode[len] = code;
        h->firstsym[len] = idx;
        idx += h->counts[len];
    }
    idx = 0;
    for (len = 1; len <= 15; ++len) {
        for (i = 0; i < n; ++i) {
            if (lengths[i] == len) {
                h->symbols[idx++] = i;
            }
        }
    }
    return 1;
}

static int bh_huff_decode(BhBitReader *br, const BhHuff *h)
{
    int len, code, idx;
    bh_u32 b;
    code = 0;
    for (len = 1; len <= h->maxbits; ++len) {
        if (!bh_br_bits(br, 1, &b)) return -1;
        code = (code << 1) | (int)(b & 1u);
        if (h->counts[len] > 0) {
            idx = code - h->firstcode[len];
            if (idx >= 0 && idx < h->counts[len]) {
                return h->symbols[h->firstsym[len] + idx];
            }
        }
    }
    return -1;
}

static const int bh_len_base[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
    35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
};
static const int bh_len_extra[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
    3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
};
static const int bh_dist_base[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
    257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193,
    12289, 16385, 24577
};
static const int bh_dist_extra[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
    7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};

typedef struct {
    bh_u8 *buf;
    bh_u32 len;
    bh_u32 cap;
} BhOut;

static int bh_out_reserve(BhOut *o, bh_u32 need)
{
    bh_u32 ncap;
    bh_u8 *nb;
    if (need <= o->cap) return 1;
    ncap = o->cap ? o->cap : 1024u;
    while (ncap < need) {
        if (ncap > 0xFFFFFFF0u) return 0;
        ncap = (ncap < 0x80000000u) ? (ncap * 2u) : 0xFFFFFFFFu;
    }
    nb = (bh_u8 *)realloc(o->buf, (size_t)ncap);
    if (!nb) return 0;
    o->buf = nb;
    o->cap = ncap;
    return 1;
}

static int bh_inflate_codes(BhBitReader *br, BhOut *o,
                            const BhHuff *lit, const BhHuff *dist)
{
    int sym, i;
    bh_u32 extra;
    int length, distance, dbase;
    bh_u32 start;

    for (;;) {
        sym = bh_huff_decode(br, lit);
        if (sym < 0) return 0;
        if (sym < 256) {
            if (!bh_out_reserve(o, o->len + 1)) return 0;
            o->buf[o->len++] = (bh_u8)sym;
        } else if (sym == 256) {
            return 1;
        } else {
            if (sym < 257 || sym > 285) return 0;
            i = sym - 257;
            length = bh_len_base[i];
            if (bh_len_extra[i]) {
                if (!bh_br_bits(br, bh_len_extra[i], &extra)) return 0;
                length += (int)extra;
            }
            sym = bh_huff_decode(br, dist);
            if (sym < 0 || sym > 29) return 0;
            distance = bh_dist_base[sym];
            if (bh_dist_extra[sym]) {
                if (!bh_br_bits(br, bh_dist_extra[sym], &extra)) return 0;
                distance += (int)extra;
            }
            if (distance <= 0 || (bh_u32)distance > o->len) return 0;
            if (!bh_out_reserve(o, o->len + (bh_u32)length)) return 0;
            dbase = (int)o->len - distance;
            start = o->len;
            for (i = 0; i < length; ++i) {
                o->buf[start + (bh_u32)i] = o->buf[dbase + i];
            }
            o->len += (bh_u32)length;
        }
    }
}

int bh_inflate(const bh_u8 *in, bh_u32 inlen,
               bh_u8 **out, bh_u32 *outlen, bh_u32 expected)
{
    BhBitReader br;
    BhOut o;
    bh_u32 final, type, v, len, nlen;
    bh_u8 litlen[288], distlen[32];
    bh_u8 clen_order[19];
    bh_u8 clens[19];
    int i, j, hlit, hdist, hclen;
    BhHuff lit, dist, cl;

    static const bh_u8 order[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
    };

    if (!out || !outlen) return 0;
    *out = NULL;
    *outlen = 0;
    if (inlen == 0) {
        if (expected == 0) {
            *out = (bh_u8 *)malloc(1);
            if (!*out) return 0;
            return 1;
        }
        return 0;
    }
    br.in = in;
    br.len = inlen;
    br.pos = 0;
    br.bitbuf = 0;
    br.bitcnt = 0;
    o.buf = NULL;
    o.len = 0;
    o.cap = 0;
    if (expected > 0) {
        o.buf = (bh_u8 *)malloc((size_t)expected);
        if (!o.buf) return 0;
        o.cap = expected;
    }

    do {
        if (!bh_br_bits(&br, 1, &final)) goto fail;
        if (!bh_br_bits(&br, 2, &type)) goto fail;
        if (type == 0) {
            br.bitbuf = 0;
            br.bitcnt = 0;
            if (br.pos + 4 > br.len) goto fail;
            len = bh_get16(in + br.pos);
            nlen = bh_get16(in + br.pos + 2);
            br.pos += 4;
            if ((len ^ 0xFFFFu) != nlen) goto fail;
            if (br.pos + len > br.len) goto fail;
            if (!bh_out_reserve(&o, o.len + len)) goto fail;
            if (len) memcpy(o.buf + o.len, in + br.pos, (size_t)len);
            o.len += len;
            br.pos += len;
        } else if (type == 1) {
            for (i = 0; i < 144; ++i) litlen[i] = 8;
            for (i = 144; i < 256; ++i) litlen[i] = 9;
            for (i = 256; i < 280; ++i) litlen[i] = 7;
            for (i = 280; i < 288; ++i) litlen[i] = 8;
            for (i = 0; i < 32; ++i) distlen[i] = 5;
            if (!bh_huff_build(&lit, litlen, 288)) goto fail;
            if (!bh_huff_build(&dist, distlen, 32)) goto fail;
            if (!bh_inflate_codes(&br, &o, &lit, &dist)) goto fail;
        } else if (type == 2) {
            if (!bh_br_bits(&br, 5, &v)) goto fail;
            hlit = (int)v + 257;
            if (!bh_br_bits(&br, 5, &v)) goto fail;
            hdist = (int)v + 1;
            if (!bh_br_bits(&br, 4, &v)) goto fail;
            hclen = (int)v + 4;
            if (hlit > 288 || hdist > 32) goto fail;
            for (i = 0; i < 19; ++i) clens[i] = 0;
            for (i = 0; i < 19; ++i) clen_order[i] = order[i];
            for (i = 0; i < hclen; ++i) {
                if (!bh_br_bits(&br, 3, &v)) goto fail;
                clens[clen_order[i]] = (bh_u8)v;
            }
            if (!bh_huff_build(&cl, clens, 19)) goto fail;
            i = 0;
            while (i < hlit + hdist) {
                j = bh_huff_decode(&br, &cl);
                if (j < 0) goto fail;
                if (j <= 15) {
                    if (i < hlit) litlen[i] = (bh_u8)j;
                    else distlen[i - hlit] = (bh_u8)j;
                    ++i;
                } else if (j == 16) {
                    if (i == 0) goto fail;
                    if (!bh_br_bits(&br, 2, &v)) goto fail;
                    v += 3;
                    while (v > 0 && i < hlit + hdist) {
                        if (i < hlit) litlen[i] = litlen[i - 1];
                        else distlen[i - hlit] = distlen[i - hlit - 1];
                        ++i;
                        --v;
                    }
                } else if (j == 17) {
                    if (!bh_br_bits(&br, 3, &v)) goto fail;
                    v += 3;
                    while (v > 0 && i < hlit + hdist) {
                        if (i < hlit) litlen[i] = 0;
                        else distlen[i - hlit] = 0;
                        ++i;
                        --v;
                    }
                } else if (j == 18) {
                    if (!bh_br_bits(&br, 7, &v)) goto fail;
                    v += 11;
                    while (v > 0 && i < hlit + hdist) {
                        if (i < hlit) litlen[i] = 0;
                        else distlen[i - hlit] = 0;
                        ++i;
                        --v;
                    }
                } else {
                    goto fail;
                }
            }
            if (i != hlit + hdist) goto fail;
            if (!bh_huff_build(&lit, litlen, hlit)) goto fail;
            if (!bh_huff_build(&dist, distlen, hdist)) goto fail;
            if (!bh_inflate_codes(&br, &o, &lit, &dist)) goto fail;
        } else {
            goto fail;
        }
    } while (!final);

    if (expected > 0 && o.len != expected) goto fail;
    if (expected == 0 && o.buf == NULL) {
        o.buf = (bh_u8 *)malloc(1);
        if (!o.buf) return 0;
    }
    *out = o.buf;
    *outlen = o.len;
    return 1;

fail:
    if (o.buf) free(o.buf);
    return 0;
}

/* ---------------------------------------------------------------------- */
/* raw DEFLATE encoder (fixed Huffman, LZ77 hash chains)                  */
/* ---------------------------------------------------------------------- */

typedef struct {
    bh_u8 *buf;
    bh_u32 len;
    bh_u32 cap;
    bh_u32 bitbuf;
    int bitcnt;
    int err;
} BhBitWriter;

static void bh_bw_byte(BhBitWriter *bw, bh_u8 b)
{
    if (bw->err) return;
    if (bw->len >= bw->cap) {
        bh_u32 ncap;
        bh_u8 *nb;
        ncap = bw->cap ? bw->cap * 2u : 1024u;
        if (ncap <= bw->cap) {
            bw->err = 1;
            return;
        }
        nb = (bh_u8 *)realloc(bw->buf, (size_t)ncap);
        if (!nb) {
            bw->err = 1;
            return;
        }
        bw->buf = nb;
        bw->cap = ncap;
    }
    bw->buf[bw->len++] = b;
}

static void bh_bw_bits(BhBitWriter *bw, bh_u32 val, int n)
{
    if (bw->err || n <= 0) return;
    bw->bitbuf |= (val & ((1UL << n) - 1UL)) << bw->bitcnt;
    bw->bitcnt += n;
    while (bw->bitcnt >= 8) {
        bh_bw_byte(bw, (bh_u8)(bw->bitbuf & 0xFFu));
        bw->bitbuf >>= 8;
        bw->bitcnt -= 8;
    }
}

static bh_u32 bh_reverse_bits(bh_u32 code, int n)
{
    bh_u32 r;
    int i;
    r = 0;
    for (i = 0; i < n; ++i) {
        r = (r << 1) | (code & 1u);
        code >>= 1;
    }
    return r;
}

static void bh_bw_huff(BhBitWriter *bw, bh_u32 code, int n)
{
    bh_bw_bits(bw, bh_reverse_bits(code, n), n);
}

typedef struct {
    int len[288];
    bh_u32 code[288];
} BhCodeSet;

static void bh_build_codes(BhCodeSet *cs, const bh_u8 *lengths, int n)
{
    int counts[16], next[16];
    int i, len, code;
    for (i = 0; i < 16; ++i) {
        counts[i] = 0;
        next[i] = 0;
    }
    for (i = 0; i < n; ++i) {
        cs->len[i] = lengths[i];
        cs->code[i] = 0;
        counts[lengths[i]]++;
    }
    counts[0] = 0;
    code = 0;
    for (len = 1; len <= 15; ++len) {
        code = (code + counts[len - 1]) << 1;
        next[len] = code;
    }
    for (i = 0; i < n; ++i) {
        len = lengths[i];
        if (len) cs->code[i] = (bh_u32)next[len]++;
    }
}

static int bh_bw_flush(BhBitWriter *bw)
{
    if (bw->err) return 0;
    if (bw->bitcnt > 0) {
        bh_bw_byte(bw, (bh_u8)(bw->bitbuf & 0xFFu));
        bw->bitbuf = 0;
        bw->bitcnt = 0;
    }
    return !bw->err;
}

static void bh_emit_length(BhBitWriter *bw, const BhCodeSet *lit, int length)
{
    int i, sym, extra, val;
    i = 28;
    while (i > 0 && length < bh_len_base[i]) --i;
    sym = 257 + i;
    extra = bh_len_extra[i];
    val = length - bh_len_base[i];
    bh_bw_huff(bw, lit->code[sym], lit->len[sym]);
    if (extra) bh_bw_bits(bw, (bh_u32)val, extra);
}

static void bh_emit_dist(BhBitWriter *bw, const BhCodeSet *dist, int distance)
{
    int i, sym, extra, val;
    i = 29;
    while (i > 0 && distance < bh_dist_base[i]) --i;
    sym = i;
    extra = bh_dist_extra[i];
    val = distance - bh_dist_base[i];
    bh_bw_huff(bw, dist->code[sym], dist->len[sym]);
    if (extra) bh_bw_bits(bw, (bh_u32)val, extra);
}

#define BH_WSIZE 32768
#define BH_HSIZE 32768
#define BH_HMASK (BH_HSIZE - 1)
#define BH_WMASK (BH_WSIZE - 1)

static bh_u32 bh_hash3(const bh_u8 *p)
{
    return ((((bh_u32)p[0]) << 10) ^
            (((bh_u32)p[1]) << 5) ^
            ((bh_u32)p[2])) & BH_HMASK;
}

int bh_deflate(const bh_u8 *in, bh_u32 inlen,
               bh_u8 **out, bh_u32 *outlen, int level)
{
    BhCodeSet lit, dist;
    bh_u8 litlens[288], distlens[32];
    BhBitWriter bw;
    int *head = NULL, *prev = NULL;
    bh_u32 pos;
    bh_u32 hash;
    int best_len, best_dist, chain, max_chain;
    int cur_len, cand, nextcand, limit;
    bh_u32 maxlen;
    int i, k;

    if (!out || !outlen) return 0;
    *out = NULL;
    *outlen = 0;
    for (i = 0; i < 144; ++i) litlens[i] = 8;
    for (i = 144; i < 256; ++i) litlens[i] = 9;
    for (i = 256; i < 280; ++i) litlens[i] = 7;
    for (i = 280; i < 288; ++i) litlens[i] = 8;
    for (i = 0; i < 32; ++i) distlens[i] = 5;
    bh_build_codes(&lit, litlens, 288);
    bh_build_codes(&dist, distlens, 32);

    bw.buf = NULL;
    bw.len = 0;
    bw.cap = 0;
    bw.bitbuf = 0;
    bw.bitcnt = 0;
    bw.err = 0;

    /* final block, fixed Huffman (BFINAL=1, BTYPE=01) */
    bh_bw_bits(&bw, 1, 1);
    bh_bw_bits(&bw, 1, 2);

    head = (int *)malloc(BH_HSIZE * sizeof(int));
    prev = (int *)malloc(BH_WSIZE * sizeof(int));
    if (!head || !prev) {
        if (head) free(head);
        if (prev) free(prev);
        return 0;
    }
    for (i = 0; i < BH_HSIZE; ++i) head[i] = -1;
    for (i = 0; i < BH_WSIZE; ++i) prev[i] = -1;

    max_chain = (level <= 1) ? 16 : (level >= 9 ? 256 : 96);
    pos = 0;
    while (pos < inlen) {
        best_len = 0;
        best_dist = 0;
        if (pos + 2 < inlen) {
            hash = bh_hash3(in + pos);
            cand = head[hash];
            chain = max_chain;
            maxlen = inlen - pos;
            if (maxlen > 258u) maxlen = 258u;
            while (cand >= 0 && chain-- > 0) {
                if ((bh_u32)cand >= pos) break;
                if (pos - (bh_u32)cand > BH_WSIZE) break;
                if (in[cand] == in[pos] &&
                    in[cand + 1] == in[pos + 1] &&
                    in[cand + 2] == in[pos + 2]) {
                    cur_len = 3;
                    limit = (int)maxlen;
                    while (cur_len < limit &&
                           in[cand + cur_len] == in[pos + cur_len]) {
                        ++cur_len;
                    }
                    if (cur_len > best_len) {
                        best_len = cur_len;
                        best_dist = (int)(pos - (bh_u32)cand);
                        if (cur_len >= (int)maxlen) break;
                    }
                }
                nextcand = prev[cand & BH_WMASK];
                if (nextcand >= cand) break;
                cand = nextcand;
            }
            prev[pos & BH_WMASK] = head[hash];
            head[hash] = (int)pos;
        }
        if (best_len >= 3) {
            bh_emit_length(&bw, &lit, best_len);
            bh_emit_dist(&bw, &dist, best_dist);
            for (k = 1; k < best_len; ++k) {
                if (pos + (bh_u32)k + 2 < inlen) {
                    hash = bh_hash3(in + pos + (bh_u32)k);
                    prev[(pos + (bh_u32)k) & BH_WMASK] = head[hash];
                    head[hash] = (int)(pos + (bh_u32)k);
                }
            }
            pos += (bh_u32)best_len;
        } else {
            bh_bw_huff(&bw, lit.code[in[pos]], lit.len[in[pos]]);
            ++pos;
        }
    }
    /* end of block */
    bh_bw_huff(&bw, lit.code[256], lit.len[256]);
    if (!bh_bw_flush(&bw)) {
        free(head);
        free(prev);
        if (bw.buf) free(bw.buf);
        return 0;
    }
    free(head);
    free(prev);
    *out = bw.buf;
    *outlen = bw.len;
    return 1;
}

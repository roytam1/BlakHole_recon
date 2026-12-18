#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

#include "bh.h"

#define BH_MAX_PATH 4096
#define BH_MAX_NAME 2048

typedef struct {
    char full_path[BH_MAX_PATH];
    char stored_name[BH_MAX_NAME];
    bh_u32 size;
    bh_u16 dtime;
    bh_u16 ddate;
    bh_u16 attr;
    int written;
    int skipped;
} SourceFile;

typedef struct {
    SourceFile *items;
    size_t count;
    size_t cap;
} SourceList;

typedef struct {
    char *name;
    bh_u32 offset;
    bh_u32 csize;
    bh_u32 total;
    bh_u16 dtime;
    bh_u16 ddate;
} OldEntry;

typedef struct {
    OldEntry *items;
    size_t count;
    size_t cap;
} OldList;

static void *bh_xmalloc(size_t n)
{
    void *p;
    if (n == 0) n = 1;
    p = malloc(n);
    return p;
}

static int source_add(SourceList *list, const SourceFile *sf)
{
    SourceFile *ni;
    size_t ncap;
    if (list->count >= list->cap) {
        ncap = list->cap ? list->cap * 2 : 32;
        ni = (SourceFile *)realloc(list->items, ncap * sizeof(SourceFile));
        if (!ni) return 0;
        list->items = ni;
        list->cap = ncap;
    }
    list->items[list->count++] = *sf;
    return 1;
}

static int old_add(OldList *list, const OldEntry *oe)
{
    OldEntry *ni;
    size_t ncap;
    if (list->count >= list->cap) {
        ncap = list->cap ? list->cap * 2 : 16;
        ni = (OldEntry *)realloc(list->items, ncap * sizeof(OldEntry));
        if (!ni) return 0;
        list->items = ni;
        list->cap = ncap;
    }
    list->items[list->count++] = *oe;
    return 1;
}

static void old_free(OldList *list)
{
    size_t i;
    for (i = 0; i < list->count; ++i) free(list->items[i].name);
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static void source_free(SourceList *list)
{
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static void normalize_win_path(const char *in, char *out, size_t cap)
{
    bh_copy(out, cap, in);
    bh_slashes_to_back(out);
}

/* Case insensitive prefix compare for narrow strings, n bytes. */
static int strnicmp_win(const char *a, const char *b, size_t n)
{
    size_t i;
    for (i = 0; i < n; ++i) {
        unsigned char ca, cb;
        ca = (unsigned char)a[i];
        cb = (unsigned char)b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
        if (ca != cb) return (int)ca - (int)cb;
        if (ca == 0) return 0;
    }
    return 0;
}

static void make_stored_name(const char *full_path, const char *leaf,
                             const char *cwd, int store_mode,
                             char *out, size_t cap)
{
    char tmp[BH_MAX_PATH];
    size_t cwdlen;
    const char *rel;

    out[0] = '\0';
    if (store_mode == 0) {
        bh_copy(out, cap, leaf);
    } else if (store_mode == 1) {
        rel = NULL;
        bh_copy(tmp, sizeof(tmp), full_path);
        bh_slashes_to_back(tmp);
        cwdlen = strlen(cwd);
        while (cwdlen > 0 && cwd[cwdlen - 1] == '\\') --cwdlen;
        if (cwdlen > 0 && strlen(tmp) > cwdlen &&
            tmp[cwdlen] == '\\' &&
            strnicmp_win(tmp, cwd, cwdlen) == 0) {
            rel = tmp + cwdlen + 1;
        } else {
            rel = tmp;
        }
        bh_copy(out, cap, rel);
        while (*out == '\\' || *out == '/') {
            memmove(out, out + 1, strlen(out) + 1);
        }
        bh_slashes_to_forward(out);
    } else {
        bh_copy(tmp, sizeof(tmp), full_path);
        bh_slashes_to_forward(tmp);
        if (tmp[1] == ':') {
            memmove(tmp, tmp + 2, strlen(tmp + 2) + 1);
        }
        if (tmp[0] != '/') {
            bh_copy(out, cap, "/");
            bh_cat(out, cap, tmp);
        } else {
            bh_copy(out, cap, tmp);
        }
    }
    while (out[0] == '.' && (out[1] == '/' || out[1] == '\\')) {
        memmove(out, out + 2, strlen(out + 2) + 1);
    }
    if (out[0] == '\0') bh_copy(out, cap, leaf);
}

static void collect_spec(const char *spec_in, int recursive, int store_mode,
                         int use_sys_date, const char *cwd, SourceList *list)
{
    char spec[BH_MAX_PATH];
    char dir_part[BH_MAX_PATH];
    char child[BH_MAX_PATH];
    char full[BH_MAX_PATH];
    char sub_spec[BH_MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    const char *p, *last;
    size_t dlen;
    SourceFile sf;

    normalize_win_path(spec_in, spec, sizeof(spec));
    /* work out directory prefix including trailing separator */
    last = NULL;
    for (p = spec; *p; ++p) {
        if (*p == '\\' || *p == '/' || *p == ':') last = p;
    }
    if (last) {
        dlen = (size_t)(last - spec) + 1;
        if (dlen >= sizeof(dir_part)) dlen = sizeof(dir_part) - 1;
        memcpy(dir_part, spec, dlen);
        dir_part[dlen] = '\0';
    } else {
        dir_part[0] = '\0';
    }

    h = FindFirstFileA(spec, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (strcmp(fd.cFileName, ".") == 0 ||
            strcmp(fd.cFileName, "..") == 0) {
            continue;
        }
        bh_copy(child, sizeof(child), dir_part);
        bh_cat(child, sizeof(child), fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (recursive) {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                    bh_copy(sub_spec, sizeof(sub_spec), child);
                    bh_cat(sub_spec, sizeof(sub_spec), "\\*.*");
                    collect_spec(sub_spec, recursive, store_mode,
                                 use_sys_date, cwd, list);
                }
            }
            continue;
        }
        if (fd.nFileSizeHigh != 0) {
            fprintf(stderr, "ERROR: file too large (32-bit BH archive): %s\n",
                    child);
            continue;
        }
        if (!GetFullPathNameA(child, (DWORD)sizeof(full), full, NULL)) {
            bh_copy(full, sizeof(full), child);
        }
        memset(&sf, 0, sizeof(sf));
        bh_copy(sf.full_path, sizeof(sf.full_path), child);
        bh_copy(sf.stored_name, sizeof(sf.stored_name), "");
        make_stored_name(full, fd.cFileName, cwd, store_mode,
                         sf.stored_name, sizeof(sf.stored_name));
        sf.size = (bh_u32)fd.nFileSizeLow;
        sf.attr = (bh_u16)(fd.dwFileAttributes & 0xFFFFu);
        if (sf.attr == 0) sf.attr = 0x20;
        if (use_sys_date) {
            bh_dos_now(&sf.dtime, &sf.ddate);
        } else {
            FILETIME lft;
            WORD ft, fdte;
            ft = 0;
            fdte = 0;
            if (FileTimeToLocalFileTime(&fd.ftLastWriteTime, &lft)) {
                FileTimeToDosDateTime(&lft, &fdte, &ft);
            }
            if (ft == 0 && fdte == 0) {
                bh_dos_now(&sf.dtime, &sf.ddate);
            } else {
                sf.dtime = (bh_u16)ft;
                sf.ddate = (bh_u16)fdte;
            }
        }
        if (!source_add(list, &sf)) {
            fprintf(stderr, "ERROR: out of memory\n");
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

static int read_source_file(const SourceFile *sf, bh_u8 **data,
                            bh_u32 *size, bh_u32 *crc)
{
    FILE *f;
    long sz;
    bh_u8 *buf;
    size_t got;

    f = fopen(sf->full_path, "rb");
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return 0;
    }
    sz = ftell(f);
    if (sz < 0) {
        fclose(f);
        return 0;
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return 0;
    }
    buf = (bh_u8 *)bh_xmalloc((size_t)sz + 1);
    if (!buf) {
        fclose(f);
        return 0;
    }
    got = 0;
    if (sz > 0) got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if ((long)got != sz) {
        free(buf);
        return 0;
    }
    *data = buf;
    *size = (bh_u32)sz;
    *crc = bh_crc32(buf, (size_t)sz);
    return 1;
}

static char g_password[256];

static int make_encrypted_header(bh_u32 crc, bh_u8 *hdr)
{
    BhCrypt c;
    bh_u8 r, p;
    int i;
    bh_crypt_init(&c, g_password);
    for (i = 0; i < 10; ++i) {
        r = bh_random_byte();
        p = (bh_u8)(r ^ bh_crypt_stream_byte(&c));
        bh_crypt_update(&c, r);
        hdr[i] = p;
    }
    r = (bh_u8)((crc >> 16) & 0xFFu);
    p = (bh_u8)(r ^ bh_crypt_stream_byte(&c));
    bh_crypt_update(&c, r);
    hdr[10] = p;
    r = (bh_u8)((crc >> 24) & 0xFFu);
    p = (bh_u8)(r ^ bh_crypt_stream_byte(&c));
    bh_crypt_update(&c, r);
    hdr[11] = p;
    return 1;
}

static int write_all(FILE *f, const void *buf, size_t len)
{
    if (len == 0) return 1;
    return fwrite(buf, 1, len, f) == len;
}

static int write_new_entry(FILE *out, const SourceFile *sf, int level,
                           int silent)
{
    bh_u8 *data = NULL;
    bh_u32 size = 0, crc = 0;
    bh_u8 *comp = NULL;
    bh_u32 clen = 0;
    const bh_u8 *payload;
    bh_u32 plen;
    bh_u8 header[BH_HEADER_SIZE];
    size_t namelen;
    int method, flags, encrypted;
    int ok = 0;

    if (!read_source_file(sf, &data, &size, &crc)) {
        fprintf(stderr, "ERROR: cannot read %s\n", sf->full_path);
        return 0;
    }
    if (level > 0 && size > 0) {
        if (bh_deflate(data, size, &comp, &clen, level) && clen < size) {
            payload = comp;
            plen = clen;
            method = BH_METHOD_DEFLATE;
            flags = (level <= 1) ? BH_FLAG_LEVEL_NORMAL : BH_FLAG_LEVEL_FAST;
        } else {
            if (comp) {
                free(comp);
                comp = NULL;
            }
            payload = data;
            plen = size;
            method = BH_METHOD_STORE;
            flags = 0;
        }
    } else {
        payload = data;
        plen = size;
        method = BH_METHOD_STORE;
        flags = 0;
    }

    encrypted = (g_password[0] != '\0');
    if (encrypted) flags |= BH_FLAG_ENCRYPTED;

    namelen = strlen(sf->stored_name);
    if (namelen > 65535u - BH_HEADER_SIZE) {
        fprintf(stderr, "ERROR: file name too long: %s\n", sf->stored_name);
        goto done;
    }
    memset(header, 0, sizeof(header));
    header[0] = BH_MAGIC0;
    header[1] = BH_MAGIC1;
    header[2] = BH_MAGIC2;
    header[3] = BH_MAGIC3;
    bh_put16(header + 4, (bh_u16)(BH_HEADER_SIZE + namelen));
    bh_put16(header + 6, (bh_u16)BH_HEADER_SIZE);
    header[8] = 0;
    header[9] = (bh_u8)flags;
    header[10] = (bh_u8)method;
    bh_put16(header + 11, sf->dtime);
    bh_put16(header + 13, sf->ddate);
    bh_put32(header + 15, plen + (encrypted ? 12u : 0u));
    bh_put32(header + 19, size);
    bh_put32(header + 23, crc);
    bh_put16(header + 27, sf->attr);
    bh_put16(header + 29, 0);
    bh_put16(header + 31, 0);
    bh_put16(header + 33, (bh_u16)namelen);
    bh_put16(header + 35, 0);

    if (!silent) {
        printf("  adding: %s  ", sf->stored_name);
        fflush(stdout);
    }
    if (!write_all(out, header, sizeof(header)) ||
        !write_all(out, sf->stored_name, namelen)) {
        fprintf(stderr, "ERROR: write failed\n");
        goto done;
    }
    if (encrypted) {
        bh_u8 hdr[12];
        BhCrypt c;
        make_encrypted_header(crc, hdr);
        if (!write_all(out, hdr, 12)) {
            fprintf(stderr, "ERROR: write failed\n");
            goto done;
        }
        /* Rebuild the exact cipher state after the 12 header bytes. */
        {
            BhCrypt cc;
            bh_u8 hd[12];
            bh_crypt_init(&cc, g_password);
            memcpy(hd, hdr, 12);
            bh_crypt_decrypt(&cc, hd, 12);
            c = cc;
        }
        /* payload may point into comp or data; encrypt in place. */
        if (payload == data) {
            bh_crypt_encrypt(&c, data, (size_t)plen);
        } else {
            bh_crypt_encrypt(&c, comp, (size_t)plen);
        }
        if (!write_all(out, payload, (size_t)plen)) {
            fprintf(stderr, "ERROR: write failed\n");
            goto done;
        }
    } else {
        if (!write_all(out, payload, (size_t)plen)) {
            fprintf(stderr, "ERROR: write failed\n");
            goto done;
        }
    }
    if (!silent) {
        printf("--> Done.\n");
        fflush(stdout);
    }
    ok = 1;

done:
    if (data) free(data);
    if (comp) free(comp);
    return ok;
}

static int parse_old_archive(const char *archive, OldList *list)
{
    FILE *f;
    bh_u8 hdr[BH_HEADER_SIZE];
    bh_u16 namelen;
    bh_u32 csize, total;
    long pos;
    OldEntry oe;
    char *name;
    size_t got;

    list->items = NULL;
    list->count = 0;
    list->cap = 0;
    f = fopen(archive, "rb");
    if (!f) return 1; /* new archive */
    pos = 0;
    for (;;) {
        if (fseek(f, pos, SEEK_SET) != 0) break;
        got = fread(hdr, 1, sizeof(hdr), f);
        if (got == 0) break;
        if (got != sizeof(hdr)) {
            fprintf(stderr, "ERROR: truncated BH archive header\n");
            fclose(f);
            return 0;
        }
        if (hdr[0] != BH_MAGIC0 || hdr[1] != BH_MAGIC1 ||
            hdr[2] != BH_MAGIC2 || hdr[3] != BH_MAGIC3) {
            fprintf(stderr, "ERROR: not a BlakHole archive: %s\n", archive);
            fclose(f);
            return 0;
        }
        namelen = bh_get16(hdr + 33);
        csize = bh_get32(hdr + 15);
        total = (bh_u32)BH_HEADER_SIZE + (bh_u32)namelen + csize;
        name = (char *)malloc((size_t)namelen + 1);
        if (!name) {
            fclose(f);
            return 0;
        }
        if (namelen > 0 &&
            fread(name, 1, (size_t)namelen, f) != (size_t)namelen) {
            free(name);
            fprintf(stderr, "ERROR: truncated BH archive file name\n");
            fclose(f);
            return 0;
        }
        name[namelen] = '\0';
        oe.name = name;
        oe.offset = (bh_u32)pos;
        oe.csize = csize;
        oe.total = total;
        oe.dtime = bh_get16(hdr + 11);
        oe.ddate = bh_get16(hdr + 13);
        if (!old_add(list, &oe)) {
            free(name);
            fclose(f);
            return 0;
        }
        pos += (long)total;
    }
    fclose(f);
    return 1;
}

static int copy_range(FILE *src, FILE *dst, bh_u32 offset, bh_u32 amount)
{
    bh_u8 buf[32768];
    bh_u32 left;
    size_t chunk;
    if (fseek(src, (long)offset, SEEK_SET) != 0) return 0;
    left = amount;
    while (left > 0) {
        chunk = left > (bh_u32)sizeof(buf) ? (bh_u32)sizeof(buf) : left;
        if (fread(buf, 1, chunk, src) != chunk) return 0;
        if (fwrite(buf, 1, chunk, dst) != chunk) return 0;
        left -= (bh_u32)chunk;
    }
    return 1;
}

static int has_bh_extension(const char *name)
{
    const char *dot;
    dot = strrchr(name, '.');
    if (!dot) return 0;
    return bh_stricmp(dot, ".bh") == 0;
}

static void display_help(void)
{
    printf("Example ARCCOMP commands:\n");
    printf("-------------------------\n\n");
    printf("   arccomp -a docs.bh *.txt\n");
    printf("   arccomp -a -r -p docs.bh *.*\n");
    printf("   arccomp -a -c0 -ssecret stuff.bh *.*\n\n");
    printf("Usage:\n------\n\n");
    printf("  ARCCOMP {-commands} archive.bh filespec {files ...}\n\n");
    printf("Commands:\n---------\n\n");
    printf("   a           : add files to archive (default)\n");
    printf("   u           : update files to archive\n");
    printf("   m           : move files to archive (files only)\n");
    printf("   r           : recurse subdirectories\n");
    printf("   p|P         : store relative Pathnames|store full Pathnames\n");
    printf("   c<0..2>     : compression level (0 store, 1 normal, 2 maximal)\n");
    printf("   s<password> : scramble with password\n");
    printf("   o           : store date using the current system's date\n");
}

int main(int argc, char **argv)
{
    int ai;
    size_t i, j;
    int mode_move = 0;
    int mode_update = 0;
    int recursive = 0;
    int store_mode = 0;
    int use_sys_date = 0;
    int level = 2;
    char archive[BH_MAX_PATH];
    char cwd[BH_MAX_PATH];
    char temp_path[BH_MAX_PATH];
    FILE *oldf = NULL;
    FILE *outf = NULL;
    OldList old;
    SourceList sources;
    char **specs = NULL;
    int nspecs = 0;
    int arg_ok = 1;
    int archive_exists = 0;
    int *replace_src = NULL;
    int written_any = 0;
    bh_u8 first4[4];
    size_t got;

    bh_crc32_init();
    printf("ARChiverCOMPressor %s  Copyright(c) 1998,1999 by Ivan Petrovic  "
           "(BlakHole reconstruction)\n", BH_VERSION);
    printf("Archive compression utility -- BH (BlakHole)\n\n");

    memset(&old, 0, sizeof(old));
    memset(&sources, 0, sizeof(sources));
    archive[0] = '\0';

    if (argc <= 1) {
        display_help();
        return 0;
    }

    specs = (char **)calloc((size_t)argc, sizeof(char *));
    if (!specs) return 1;

    for (ai = 1; ai < argc; ++ai) {
        const char *arg;
        arg = argv[ai];
        if (arg[0] == '-' || arg[0] == '/') {
            char opt;
            opt = (char)toupper((unsigned char)(arg[1] ? arg[1] : 0));
            if (opt == 'A') {
                mode_move = 0;
                mode_update = 0;
            } else if (opt == 'U') {
                mode_move = 0;
                mode_update = 1;
            } else if (opt == 'M') {
                mode_move = 1;
                mode_update = 0;
            } else if (opt == 'O') {
                use_sys_date = 1;
            } else if (opt == 'R') {
                recursive = 1;
            } else if (opt == 'P') {
                if (arg[1] == 'p' || arg[1] == 'P') {
                    if (arg[1] == 'p') store_mode = 1;
                    else store_mode = 2;
                }
            } else if (opt == 'C') {
                if (strlen(arg) == 3) {
                    if (arg[2] == '0') level = 0;
                    else if (arg[2] == '1') level = 1;
                    else if (arg[2] == '2') level = 2;
                    else {
                        printf("ERROR: Invalid compresion level\n");
                    }
                }
            } else if (opt == 'S') {
                bh_copy(g_password, sizeof(g_password), arg + 2);
            } else {
                printf("ERROR: %s is an invalid option.\n", arg);
                arg_ok = 0;
                break;
            }
        } else {
            if (archive[0] == '\0') {
                bh_copy(archive, sizeof(archive), arg);
            } else {
                specs[nspecs++] = argv[ai];
            }
        }
    }
    if (!arg_ok || archive[0] == '\0') {
        display_help();
        free(specs);
        return 0;
    }
    if (nspecs == 0) {
        specs[nspecs++] = "*.*";
    }

    bh_get_cwd(cwd, sizeof(cwd));
    archive_exists = bh_file_exists(archive);
    if (archive_exists) {
        oldf = fopen(archive, "rb");
        if (!oldf) {
            fprintf(stderr, "ERROR: cannot open archive: %s\n", archive);
            free(specs);
            return 1;
        }
        got = fread(first4, 1, 4, oldf);
        if (got != 4 || first4[0] != BH_MAGIC0 || first4[1] != BH_MAGIC1 ||
            first4[2] != BH_MAGIC2 || first4[3] != BH_MAGIC3) {
            fprintf(stderr, "ERROR: Compression not supported for this type "
                            "of file.\n");
            fclose(oldf);
            free(specs);
            return 1;
        }
        if (!parse_old_archive(archive, &old)) {
            fclose(oldf);
            free(specs);
            return 1;
        }
    } else {
        if (!has_bh_extension(archive)) {
            printf("Archive: %s\n", archive);
            printf("   ERROR: Compression not supported for this type of file.\n");
            free(specs);
            return 1;
        }
    }

    bh_random_seed((bh_u32)time(NULL) ^ (bh_u32)GetCurrentProcessId());

    /* Collect source files before creating the temporary archive. */
    for (i = 0; i < (size_t)nspecs; ++i) {
        collect_spec(specs[i], recursive, store_mode, use_sys_date,
                     cwd, &sources);
    }

    if (sources.count == 0) {
        printf("WARNING: Nothing to add or update...\n");
        source_free(&sources);
        old_free(&old);
        if (oldf) fclose(oldf);
        free(specs);
        return 0;
    }

    replace_src = (int *)malloc(old.count * sizeof(int));
    if (!replace_src) {
        source_free(&sources);
        old_free(&old);
        if (oldf) fclose(oldf);
        free(specs);
        return 1;
    }
    for (i = 0; i < old.count; ++i) replace_src[i] = -1;

    /* Match new files against old entries. */
    for (i = 0; i < sources.count; ++i) {
        SourceFile *sf = &sources.items[i];
        for (j = 0; j < old.count; ++j) {
            if (replace_src[j] != -1) continue;
            if (bh_stricmp(old.items[j].name, sf->stored_name) == 0) {
                if (mode_update) {
                    if (bh_dos_compare(sf->dtime, sf->ddate,
                                       old.items[j].dtime,
                                       old.items[j].ddate) <= 0) {
                        sf->skipped = 1;
                        break;
                    }
                }
                replace_src[j] = (int)i;
                break;
            }
        }
    }

    printf("Archive: %s\n", archive);
    fflush(stdout);

    bh_copy(temp_path, sizeof(temp_path), archive);
    bh_cat(temp_path, sizeof(temp_path), ".tmp");
    DeleteFileA(temp_path);
    outf = fopen(temp_path, "wb");
    if (!outf) {
        fprintf(stderr, "ERROR: cannot create temporary archive: %s\n",
                temp_path);
        free(replace_src);
        source_free(&sources);
        old_free(&old);
        if (oldf) fclose(oldf);
        free(specs);
        return 1;
    }

    /* Copy/replace old entries in their original order. */
    for (j = 0; j < old.count; ++j) {
        if (replace_src[j] != -1) {
            SourceFile *sf = &sources.items[replace_src[j]];
            if (!write_new_entry(outf, sf, level, 0)) {
                fclose(outf);
                DeleteFileA(temp_path);
                free(replace_src);
                source_free(&sources);
                old_free(&old);
                if (oldf) fclose(oldf);
                free(specs);
                return 1;
            }
            sf->written = 1;
            written_any = 1;
        } else {
            if (!copy_range(oldf, outf, old.items[j].offset,
                            old.items[j].total)) {
                fprintf(stderr, "ERROR: cannot copy old archive entry\n");
                fclose(outf);
                DeleteFileA(temp_path);
                free(replace_src);
                source_free(&sources);
                old_free(&old);
                if (oldf) fclose(oldf);
                free(specs);
                return 1;
            }
        }
    }

    /* Append new entries. */
    for (i = 0; i < sources.count; ++i) {
        SourceFile *sf = &sources.items[i];
        int is_replacement = 0;
        if (sf->skipped) continue;
        for (j = 0; j < old.count; ++j) {
            if (replace_src[j] == (int)i) {
                is_replacement = 1;
                break;
            }
        }
        if (is_replacement) continue;
        if (!write_new_entry(outf, sf, level, 0)) {
            fclose(outf);
            DeleteFileA(temp_path);
            free(replace_src);
            source_free(&sources);
            old_free(&old);
            if (oldf) fclose(oldf);
            free(specs);
            return 1;
        }
        sf->written = 1;
        written_any = 1;
    }

    if (fclose(outf) != 0) {
        fprintf(stderr, "ERROR: cannot finish archive\n");
        DeleteFileA(temp_path);
        free(replace_src);
        source_free(&sources);
        old_free(&old);
        if (oldf) fclose(oldf);
        free(specs);
        return 1;
    }
    outf = NULL;
    if (oldf) {
        fclose(oldf);
        oldf = NULL;
    }
    if (!written_any && !archive_exists) {
        DeleteFileA(temp_path);
        printf("WARNING: Nothing to add or update...\n");
        free(replace_src);
        source_free(&sources);
        old_free(&old);
        free(specs);
        return 0;
    }
    if (!archive_exists) {
        if (!MoveFileA(temp_path, archive)) {
            fprintf(stderr, "ERROR: cannot create archive: %s\n", archive);
            DeleteFileA(temp_path);
            free(replace_src);
            source_free(&sources);
            old_free(&old);
            free(specs);
            return 1;
        }
    } else {
        if (!DeleteFileA(archive)) {
            fprintf(stderr, "ERROR: cannot replace archive: %s\n", archive);
            DeleteFileA(temp_path);
            free(replace_src);
            source_free(&sources);
            old_free(&old);
            free(specs);
            return 1;
        }
        if (!MoveFileA(temp_path, archive)) {
            fprintf(stderr, "ERROR: cannot replace archive: %s\n", archive);
            DeleteFileA(temp_path);
            free(replace_src);
            source_free(&sources);
            old_free(&old);
            free(specs);
            return 1;
        }
    }

    if (mode_move) {
        for (i = 0; i < sources.count; ++i) {
            SourceFile *sf = &sources.items[i];
            if (sf->written) {
                char fullarc[BH_MAX_PATH];
                char fullsrc[BH_MAX_PATH];
                GetFullPathNameA(archive, (DWORD)sizeof(fullarc), fullarc, NULL);
                GetFullPathNameA(sf->full_path, (DWORD)sizeof(fullsrc),
                                 fullsrc, NULL);
                if (bh_stricmp(fullarc, fullsrc) != 0) {
                    DeleteFileA(sf->full_path);
                }
            }
        }
    }

    if (!written_any) {
        printf("WARNING: Nothing to add or update...\n");
    }

    free(replace_src);
    source_free(&sources);
    old_free(&old);
    free(specs);
    return 0;
}

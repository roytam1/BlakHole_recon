#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "bh.h"

#define BH_MAX_PATH 4096
#define BH_MAX_NAME 2048

#define MODE_EXTRACT 0
#define MODE_LIST 1
#define MODE_TEST 2

typedef struct {
    int mode;
    int create_dirs;
    int overwrite;
    int overwrite_newer;
    int rename_existing;
    int freshen;
    int overwrite_all;
    int quit;
    char extract_to[BH_MAX_PATH];
    char password[256];
    int have_password;
} ExtOptions;

static int write_all_file(FILE *f, const bh_u8 *buf, size_t len)
{
    if (len == 0) return 1;
    return fwrite(buf, 1, len, f) == len;
}

static void display_help(void)
{
    printf("\nExample ARCEXT commands:\n");
    printf("------------------------\n\n");
    printf("   arcext archive.bh                 -- extract all files\n");
    printf("   arcext -v archive.bh             -- list files\n");
    printf("   arcext -t archive.bh             -- test archive\n");
    printf("   arcext -p c:\\mydocs archive.bh   -- extract to c:\\mydocs\n");
    printf("   arcext -u -o archive.bh          -- extract only newer files\n\n");
    printf("Usage:\n------\n\n");
    printf("  ARCEXT {-commands} archive.bh {files ...}\n\n");
    printf("Commands:\n---------\n\n");
    printf("   e : extract files from archive (default)\n");
    printf("   v : list contents of archive\n");
    printf("   t : test archive integrity\n");
    printf("   o : overwrite existing files without prompting\n");
    printf("   f : freshen -- extract newer version of existing files only\n");
    printf("   u : update  -- extract only newer or nonexisting files\n");
    printf("   r : rename  -- automatically rename extracted files on conflict\n");
    printf("   d : restore/create directory structure stored in archive\n");
    printf("   p outputpath : extract files to outputpath\n");
}

static int entry_matches(char **filters, int nfilters, const char *name)
{
    int i;
    const char *base;
    if (nfilters <= 0) return 1;
    base = bh_basename(name);
    for (i = 0; i < nfilters; ++i) {
        if (bh_wild_match(filters[i], name)) return 1;
        if (bh_wild_match(filters[i], base)) return 1;
    }
    return 0;
}

static void make_display_name(const char *stored, char *out, size_t cap)
{
    bh_copy(out, cap, stored);
    bh_slashes_to_back(out);
}

static int find_magic_offset(FILE *f, bh_u32 *offset_out)
{
    long fsize;
    bh_u8 *buf;
    size_t got;
    long i;
    long limit;

    if (fseek(f, 0, SEEK_END) != 0) return 0;
    fsize = ftell(f);
    if (fsize < 4) return 0;
    if (fseek(f, 0, SEEK_SET) != 0) return 0;
    buf = (bh_u8 *)malloc((size_t)fsize);
    if (!buf) return 0;
    got = fread(buf, 1, (size_t)fsize, f);
    if ((long)got != fsize) {
        free(buf);
        return 0;
    }
    limit = fsize - 4;
    for (i = 0; i <= limit; ++i) {
        if (buf[i] == BH_MAGIC0 && buf[i + 1] == BH_MAGIC1 &&
            buf[i + 2] == BH_MAGIC2 && buf[i + 3] == BH_MAGIC3) {
            *offset_out = (bh_u32)i;
            free(buf);
            return 1;
        }
    }
    free(buf);
    return 0;
}

static int decrypt_entry_header(const bh_u8 *hdr_in, const char *password,
                                bh_u8 flags, bh_u32 crc,
                                bh_u16 dtime, bh_u16 ddate, BhCrypt *state)
{
    BhCrypt c;
    bh_u8 tmp[12];
    bh_u8 expected;
    (void)dtime;
    bh_crypt_init(&c, password);
    memcpy(tmp, hdr_in, 12);
    bh_crypt_decrypt(&c, tmp, 12);
    if (flags & BH_FLAG_EXTRA_CHECK) {
        expected = (bh_u8)((ddate >> 8) & 0xFFu);
    } else {
        expected = (bh_u8)((crc >> 24) & 0xFFu);
    }
    if (tmp[11] != expected) return 0;
    *state = c;
    return 1;
}

static int make_renamed_path(const char *path, char *out, size_t cap)
{
    char dir[BH_MAX_PATH];
    char base[1024];
    char stem[1024];
    char ext[256];
    char candidate[BH_MAX_PATH];
    const char *basep, *slash, *dot;
    size_t dlen;
    int idx;

    slash = NULL;
    for (basep = path; *basep; ++basep) {
        if (*basep == '\\' || *basep == '/' || *basep == ':') slash = basep;
    }
    if (slash) {
        dlen = (size_t)(slash - path) + 1;
        if (dlen >= sizeof(dir)) dlen = sizeof(dir) - 1;
        memcpy(dir, path, dlen);
        dir[dlen] = '\0';
        bh_copy(base, sizeof(base), slash + 1);
    } else {
        dir[0] = '\0';
        bh_copy(base, sizeof(base), path);
    }
    dot = strrchr(base, '.');
    if (dot && dot != base) {
        size_t slen = (size_t)(dot - base);
        if (slen >= sizeof(stem)) slen = sizeof(stem) - 1;
        memcpy(stem, base, slen);
        stem[slen] = '\0';
        bh_copy(ext, sizeof(ext), dot);
    } else {
        bh_copy(stem, sizeof(stem), base);
        ext[0] = '\0';
    }
    for (idx = 1; idx < 10000; ++idx) {
        bh_copy(candidate, sizeof(candidate), dir);
        bh_cat(candidate, sizeof(candidate), stem);
        bh_cat(candidate, sizeof(candidate), "-");
        {
            char num[32];
            sprintf(num, "%d", idx);
            bh_cat(candidate, sizeof(candidate), num);
        }
        bh_cat(candidate, sizeof(candidate), ext);
        if (!bh_file_exists(candidate)) {
            bh_copy(out, cap, candidate);
            return 1;
        }
    }
    return 0;
}

static int get_or_ask_password(ExtOptions *opt, const bh_u8 *buf,
                               bh_u8 flags, bh_u32 crc, bh_u16 dtime,
                               bh_u16 ddate, BhCrypt *state,
                               const char *display_name)
{
    int tries;
    char line[512];
    BhCrypt tmpstate;
    for (tries = 0; tries < 5; ++tries) {
        if (!opt->have_password) {
            printf("Enter password for %s: ", display_name);
            fflush(stdout);
            if (!fgets(line, sizeof(line), stdin)) return 0;
            line[strcspn(line, "\r\n")] = '\0';
            bh_copy(opt->password, sizeof(opt->password), line);
            opt->have_password = 1;
        }
        if (decrypt_entry_header(buf, opt->password, flags, crc, dtime,
                                 ddate, &tmpstate)) {
            *state = tmpstate;
            return 1;
        }
        printf("   *** Error: Incorrect password\n");
        opt->have_password = 0;
    }
    return 0;
}

static void print_list_header(const char *archive)
{
    printf("\nArchive --> %s  [BH]\n\n", archive);
    printf("Name            Length   Method   Ratio      Size      Date & Time     CRC-32\n");
    printf("------------  --------  --------  -----  --------  ------------------ --------\n");
}

static const char *method_name(int method, int flags)
{
    if (method == BH_METHOD_STORE) return "Stored";
    if (method == BH_METHOD_DEFLATE) {
        if (flags & (BH_FLAG_LEVEL_FAST | BH_FLAG_LEVEL_NORMAL)) {
            return "DeflateX";
        }
        return "DeflateN";
    }
    if (method == 1) return "LZSS";
    return "Unknown";
}

static int process_archive(const char *archive, ExtOptions *opt,
                           char **filters, int nfilters)
{
    FILE *f;
    bh_u32 start_offset;
    bh_u8 hdr[BH_HEADER_SIZE];
    size_t got;
    long pos;
    int entry_count;
    int listed_header;
    unsigned long total_usize;
    unsigned long total_csize;
    int failures;

    f = fopen(archive, "rb");
    if (!f) {
        fprintf(stderr, "ERROR: cannot open archive: %s\n", archive);
        return 1;
    }
    if (!find_magic_offset(f, &start_offset)) {
        fprintf(stderr, "Archive: %s\n", archive);
        fprintf(stderr, "   ERROR: Not a valid BlakHole archive or extraction not supported.\n");
        fclose(f);
        return 1;
    }
    if (fseek(f, (long)start_offset, SEEK_SET) != 0) {
        fclose(f);
        return 1;
    }
    entry_count = 0;
    listed_header = 0;
    total_usize = 0;
    total_csize = 0;
    failures = 0;
    pos = (long)start_offset;

    if (opt->mode == MODE_EXTRACT) {
        printf("\nArchive: %s\n", archive);
    } else if (opt->mode == MODE_TEST) {
        printf("\nArchive --> %s  [BH]\n\n", archive);
    }

    for (;;) {
        char *name;
        char display_name[BH_MAX_NAME];
        bh_u16 namelen;
        bh_u32 csize, usize, crc;
        bh_u8 flags, method;
        bh_u16 dtime, ddate, attr;
        int selected;

        if (fseek(f, pos, SEEK_SET) != 0) break;
        got = fread(hdr, 1, sizeof(hdr), f);
        if (got == 0) break;
        if (got != sizeof(hdr)) {
            fprintf(stderr, "ERROR: truncated archive header\n");
            failures++;
            break;
        }
        if (hdr[0] != BH_MAGIC0 || hdr[1] != BH_MAGIC1 ||
            hdr[2] != BH_MAGIC2 || hdr[3] != BH_MAGIC3) {
            break;
        }
        namelen = bh_get16(hdr + 33);
        csize = bh_get32(hdr + 15);
        usize = bh_get32(hdr + 19);
        crc = bh_get32(hdr + 23);
        flags = hdr[9];
        method = hdr[10];
        dtime = bh_get16(hdr + 11);
        ddate = bh_get16(hdr + 13);
        attr = bh_get16(hdr + 27);

        name = (char *)malloc((size_t)namelen + 1);
        if (!name) {
            failures++;
            break;
        }
        if (namelen > 0 &&
            fread(name, 1, (size_t)namelen, f) != (size_t)namelen) {
            free(name);
            fprintf(stderr, "ERROR: truncated archive file name\n");
            failures++;
            break;
        }
        name[namelen] = '\0';
        make_display_name(name, display_name, sizeof(display_name));

        selected = entry_matches(filters, nfilters, name);
        if (!selected) {
            pos += (long)BH_HEADER_SIZE + (long)namelen + (long)csize;
            free(name);
            continue;
        }

        if (opt->mode == MODE_LIST) {
            int ratio;
            char datebuf[64], timebuf[64];
            if (!listed_header) {
                print_list_header(archive);
                listed_header = 1;
            }
            ratio = 0;
            if (usize > 0 && usize > csize) {
                ratio = (int)(((double)usize - (double)csize) * 100.0 /
                              (double)usize);
            }
            bh_dos_format(dtime, ddate, datebuf, sizeof(datebuf),
                          timebuf, sizeof(timebuf));
            {
                size_t nl = strlen(display_name);
                if (nl > 12) {
                    printf("%s\n            ", display_name);
                } else {
                    printf("%s", display_name);
                    while (nl < 12) {
                        putchar(' ');
                        ++nl;
                    }
                }
            }
            printf("%10lu  %-8s %4d%%%11lu  %s %s %08lx\n",
                   (unsigned long)usize, method_name(method, flags), ratio,
                   (unsigned long)csize, datebuf, timebuf,
                   (unsigned long)crc);
            total_usize += (unsigned long)usize;
            total_csize += (unsigned long)csize;
            ++entry_count;
            pos += (long)BH_HEADER_SIZE + (long)namelen + (long)csize;
            free(name);
            continue;
        }

        /* Extraction or test mode. */
        {
            char outpath[BH_MAX_PATH];
            int target_ok = 1;
            int skip = 0;
            bh_u8 *buf = NULL;
            bh_u8 *out = NULL;
            bh_u32 outlen = 0;
            bh_u32 payload_len = 0;
            const bh_u8 *payload = NULL;
            int decoded = 0;
            int crc_ok = 0;
            int wrote_ok = 1;

            outpath[0] = '\0';
            if (opt->mode == MODE_EXTRACT) {
                char rel[BH_MAX_NAME];
                int exists;
                bh_sanitize_name(name, opt->create_dirs, rel, sizeof(rel));
                if (rel[0] == '\0') {
                    target_ok = 0;
                } else {
                    bh_copy(outpath, sizeof(outpath), opt->extract_to);
                    bh_cat(outpath, sizeof(outpath), rel);
                }
                exists = target_ok ? bh_file_exists(outpath) : 0;
                if (target_ok) {
                    if (opt->freshen && !exists) {
                        skip = 1;
                    }
                    if (!skip && exists &&
                        (opt->freshen || opt->overwrite_newer)) {
                        bh_u32 lsize;
                        bh_u16 lt, ld, la;
                        if (bh_file_info(outpath, &lsize, &lt, &ld, &la)) {
                            if (bh_dos_compare(dtime, ddate, lt, ld) <= 0) {
                                skip = 1;
                            }
                        }
                    }
                    if (!skip && exists) {
                        if (opt->rename_existing) {
                            if (!make_renamed_path(outpath, outpath,
                                                   sizeof(outpath))) {
                                skip = 1;
                            }
                        } else if (!(opt->overwrite || opt->overwrite_all)) {
                            char line[128];
                            int ask_again = 1;
                            while (ask_again) {
                                char *nl;
                                printf("Overwrite %s (y/n/a/q)? ",
                                       display_name);
                                fflush(stdout);
                                if (!fgets(line, sizeof(line), stdin)) {
                                    skip = 1;
                                    ask_again = 0;
                                    break;
                                }
                                nl = strchr(line, '\n');
                                if (nl) *nl = '\0';
                                switch (toupper((unsigned char)line[0])) {
                                    case 'N':
                                        skip = 1;
                                        ask_again = 0;
                                        break;
                                    case 'Q':
                                        opt->quit = 1;
                                        skip = 1;
                                        ask_again = 0;
                                        break;
                                    case 'A':
                                        opt->overwrite_all = 1;
                                        ask_again = 0;
                                        break;
                                    case 'Y':
                                        ask_again = 0;
                                        break;
                                    default:
                                        ask_again = 1;
                                        break;
                                }
                            }
                        }
                    }
                }
            }

            if (skip || !target_ok) {
                pos += (long)BH_HEADER_SIZE + (long)namelen + (long)csize;
                free(name);
                if (opt->quit) break;
                continue;
            }

            if (opt->mode == MODE_EXTRACT) {
                printf("  extracting: %s  ", display_name);
                fflush(stdout);
            } else {
                printf("  testing: %s  ", display_name);
                fflush(stdout);
            }

            if (csize > 0) {
                if (fseek(f, pos + (long)BH_HEADER_SIZE + (long)namelen,
                          SEEK_SET) != 0) {
                    printf("--> ERROR!\n");
                    failures++;
                    free(name);
                    break;
                }
                buf = (bh_u8 *)malloc((size_t)csize);
                if (!buf) {
                    printf("--> ERROR (out of memory)\n");
                    failures++;
                    free(name);
                    break;
                }
                if (fread(buf, 1, (size_t)csize, f) != (size_t)csize) {
                    printf("--> ERROR (truncated data)\n");
                    free(buf);
                    failures++;
                    free(name);
                    break;
                }
            }

            if (flags & BH_FLAG_ENCRYPTED) {
                BhCrypt c;
                if (csize < 12) {
                    printf("--> ERROR (bad encryption header)\n");
                    failures++;
                } else if (!get_or_ask_password(opt, buf, flags, crc,
                                                dtime, ddate, &c,
                                                display_name)) {
                    printf("--> ERROR (password)\n");
                    failures++;
                } else {
                    bh_crypt_decrypt(&c, buf + 12, (size_t)(csize - 12));
                    payload = buf + 12;
                    payload_len = csize - 12;
                    decoded = 1;
                }
            } else {
                payload = buf;
                payload_len = csize;
                decoded = 1;
            }

            if (decoded) {
                if (method == BH_METHOD_STORE) {
                    if (usize <= payload_len) {
                        out = (bh_u8 *)malloc(usize ? (size_t)usize : 1);
                        if (out) {
                            if (usize) {
                                memcpy(out, payload, (size_t)usize);
                            }
                            outlen = usize;
                            decoded = 1;
                        } else {
                            decoded = 0;
                        }
                    } else {
                        decoded = 0;
                    }
                } else if (method == BH_METHOD_DEFLATE) {
                    if (usize == 0 && payload_len == 0) {
                        out = (bh_u8 *)malloc(1);
                        outlen = 0;
                        decoded = (out != NULL);
                    } else {
                        decoded = bh_inflate(payload, payload_len, &out,
                                             &outlen, usize);
                    }
                } else {
                    decoded = 0;
                }
            }

            if (decoded && outlen != usize) decoded = 0;
            if (decoded) {
                bh_u32 actual_crc;
                actual_crc = bh_crc32(out, (size_t)outlen);
                crc_ok = (actual_crc == crc);
            }

            if (decoded && opt->mode == MODE_TEST) {
                printf("%s\n", crc_ok ? "--> OK" : "--> CRC ERROR!");
                if (!crc_ok) failures++;
            } else if (decoded && opt->mode == MODE_EXTRACT) {
                if (crc_ok) {
                    FILE *of;
                    char parent_test[BH_MAX_PATH];
                    bh_copy(parent_test, sizeof(parent_test), outpath);
                    if (!bh_create_parent_dirs(parent_test)) {
                        wrote_ok = 0;
                    }
                    if (wrote_ok) {
                        if (bh_file_exists(outpath)) {
                            SetFileAttributesA(outpath, FILE_ATTRIBUTE_NORMAL);
                        }
                        of = fopen(outpath, "wb");
                        if (!of) {
                            wrote_ok = 0;
                        } else {
                            if (!write_all_file(of, out, (size_t)outlen)) {
                                wrote_ok = 0;
                            }
                            if (fclose(of) != 0) wrote_ok = 0;
                        }
                    }
                    if (wrote_ok) {
                        bh_set_file_time_attr(outpath, dtime, ddate, attr);
                        printf("--> Done.\n");
                    } else {
                        printf("--> ERROR writing file\n");
                        failures++;
                    }
                } else {
                    printf("--> CRC ERROR!\n");
                    failures++;
                }
            } else {
                if (opt->mode == MODE_EXTRACT) {
                    printf("--> ERROR!\n");
                } else {
                    printf("--> ERROR!\n");
                }
                failures++;
            }

            if (buf) free(buf);
            if (out) free(out);
        }

        ++entry_count;
        pos += (long)BH_HEADER_SIZE + (long)namelen + (long)csize;
        free(name);
        if (opt->mode == MODE_EXTRACT) {
            total_usize += (unsigned long)usize;
            total_csize += (unsigned long)csize;
        }
    }

    if (opt->mode == MODE_LIST && entry_count > 0) {
        int ratio = 0;
        char datebuf[64], timebuf[64];
        bh_u32 fsize;
        bh_u16 ft, fd, fa;
        if (bh_file_info(archive, &fsize, &ft, &fd, &fa)) {
            bh_dos_format(ft, fd, datebuf, sizeof(datebuf),
                          timebuf, sizeof(timebuf));
        } else {
            bh_dos_now(&ft, &fd);
            bh_dos_format(ft, fd, datebuf, sizeof(datebuf),
                          timebuf, sizeof(timebuf));
        }
        if (total_usize > 0 && total_usize > total_csize) {
            ratio = (int)(((double)total_usize - (double)total_csize) *
                          100.0 / (double)total_usize);
        }
        printf("------------  --------  --------  -----  --------  "
               "------------------ --------\n");
        printf("*Totals%5d%10lu             %3d%%%11lu  %s %s\n",
               entry_count, total_usize, ratio, total_csize,
               datebuf, timebuf);
    }

    fclose(f);
    return failures ? 1 : 0;
}

static void normalize_win_path(const char *in, char *out, size_t cap)
{
    bh_copy(out, cap, in);
    bh_slashes_to_back(out);
}

static int process_archive_pattern(const char *spec_in, ExtOptions *opt,
                                   char **filters, int nfilters)
{
    char spec[BH_MAX_PATH];
    char dir_part[BH_MAX_PATH];
    char child[BH_MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    const char *p, *last;
    size_t dlen;
    int ret = 0;

    normalize_win_path(spec_in, spec, sizeof(spec));
    if (!bh_has_wildcards(spec)) {
        if (bh_file_exists(spec)) {
            return process_archive(spec, opt, filters, nfilters);
        }
        /* Match Delphi behaviour: no extension means wildcard extension. */
        if (!strchr(bh_basename(spec), '.')) {
            bh_cat(spec, sizeof(spec), ".*");
        } else {
            return process_archive(spec, opt, filters, nfilters);
        }
    }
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
    if (h == INVALID_HANDLE_VALUE) {
        fprintf(stderr, "ERROR: cannot find archive: %s\n", spec_in);
        return 1;
    }
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (strcmp(fd.cFileName, ".") == 0 ||
            strcmp(fd.cFileName, "..") == 0) continue;
        bh_copy(child, sizeof(child), dir_part);
        bh_cat(child, sizeof(child), fd.cFileName);
        if (process_archive(child, opt, filters, nfilters)) ret = 1;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return ret;
}

int main(int argc, char **argv)
{
    ExtOptions opt;
    char archive[BH_MAX_PATH];
    char **filters = NULL;
    int nfilters = 0;
    int i;
    int arg_ok = 1;
    int ret;

    bh_crc32_init();
    memset(&opt, 0, sizeof(opt));
    opt.mode = MODE_EXTRACT;
    bh_get_cwd(opt.extract_to, sizeof(opt.extract_to));
    if (strlen(opt.extract_to) + 1 < sizeof(opt.extract_to)) {
        bh_cat(opt.extract_to, sizeof(opt.extract_to), "\\");
    }

    printf("ARChiverEXTractor %s   Copyright(c) 1998,1999 by Ivan Petrovic  "
           "(BlakHole reconstruction)\n", BH_VERSION);
    printf("Archive extraction -- BH (BlakHole)\n");

    archive[0] = '\0';
    if (argc <= 1) {
        display_help();
        return 0;
    }
    filters = (char **)calloc((size_t)argc, sizeof(char *));
    if (!filters) return 1;

    for (i = 1; i < argc; ++i) {
        const char *arg;
        arg = argv[i];
        if (arg[0] == '-' || arg[0] == '/') {
            if (strlen(arg) != 2) {
                printf("%s is an invalid option.\n", arg);
                arg_ok = 0;
                break;
            }
            switch (toupper((unsigned char)arg[1])) {
                case 'F':
                    opt.freshen = 1;
                    break;
                case 'D':
                    opt.create_dirs = 1;
                    break;
                case 'U':
                    opt.overwrite_newer = 1;
                    break;
                case 'O':
                    opt.overwrite = 1;
                    break;
                case 'P':
                    if (i + 1 >= argc) {
                        printf("%s is an invalid option.\n", arg);
                        arg_ok = 0;
                        break;
                    }
                    ++i;
                    bh_copy(opt.extract_to, sizeof(opt.extract_to), argv[i]);
                    if (opt.extract_to[0] &&
                        opt.extract_to[strlen(opt.extract_to) - 1] != '\\' &&
                        opt.extract_to[strlen(opt.extract_to) - 1] != '/') {
                        bh_cat(opt.extract_to, sizeof(opt.extract_to), "\\");
                    }
                    break;
                case 'R':
                    opt.rename_existing = 1;
                    break;
                case 'T':
                    opt.mode = MODE_TEST;
                    break;
                case 'V':
                    opt.mode = MODE_LIST;
                    break;
                case 'E':
                    opt.mode = MODE_EXTRACT;
                    break;
                default:
                    printf("%s is an invalid option.\n", arg);
                    arg_ok = 0;
                    break;
            }
            if (!arg_ok) break;
        } else {
            if (archive[0] == '\0') {
                bh_copy(archive, sizeof(archive), arg);
            } else {
                filters[nfilters++] = argv[i];
            }
        }
    }
    if (!arg_ok || archive[0] == '\0') {
        display_help();
        free(filters);
        return 0;
    }
    if (nfilters == 0) {
        filters[nfilters++] = "*.*";
    }

    /* Normalize forward slashes in filter patterns for user convenience. */
    ret = process_archive_pattern(archive, &opt, filters, nfilters);
    free(filters);
    return ret;
}

/*
 * BlakHole (.bh) archive reconstruction.
 *
 * The BH container is a simple sequence of file records:
 *
 *   37 byte header
 *   file name (not nul terminated)
 *   optional 12 byte traditional PKZIP encryption header
 *   file data, either stored or raw DEFLATE
 *
 * All multibyte values are little endian.
 */
#ifndef BH_H
#define BH_H

#include <stdio.h>
#include <stddef.h>

typedef unsigned char bh_u8;
typedef unsigned short bh_u16;
typedef unsigned int bh_u32;

#define BH_MAGIC0 0x42
#define BH_MAGIC1 0x48
#define BH_MAGIC2 0x05
#define BH_MAGIC3 0x07
#define BH_HEADER_SIZE 37

#define BH_METHOD_STORE 0
#define BH_METHOD_DEFLATE 8

#define BH_FLAG_ENCRYPTED 0x01
#define BH_FLAG_LEVEL_FAST 0x02
#define BH_FLAG_LEVEL_NORMAL 0x04
#define BH_FLAG_EXTRA_CHECK 0x08

#define BH_VERSION "1.0b"

/* ---------------------------------------------------------------------- */
/* small utility helpers                                                  */
/* ---------------------------------------------------------------------- */

void bh_copy(char *dst, size_t cap, const char *src);
void bh_cat(char *dst, size_t cap, const char *src);
int bh_stricmp(const char *a, const char *b);

const char *bh_basename(const char *path);
int bh_has_wildcards(const char *s);
int bh_wild_match(const char *pattern, const char *name);
void bh_slashes_to_forward(char *s);
void bh_slashes_to_back(char *s);

int bh_file_exists(const char *path);
int bh_file_info(const char *path, bh_u32 *size, bh_u16 *dtime,
                 bh_u16 *ddate, bh_u16 *attr);

int bh_create_dir(const char *path);
int bh_create_parent_dirs(const char *filepath);
void bh_sanitize_name(const char *stored, int keep_dirs,
                      char *out, size_t cap);
int bh_get_cwd(char *buf, size_t cap);

/* ---------------------------------------------------------------------- */
/* CRC32 and traditional PKZIP encryption                                 */
/* ---------------------------------------------------------------------- */

void bh_crc32_init(void);
bh_u32 bh_crc32_update(bh_u32 crc, const bh_u8 *buf, size_t len);
bh_u32 bh_crc32(const bh_u8 *buf, size_t len);

typedef struct {
    bh_u32 k0;
    bh_u32 k1;
    bh_u32 k2;
} BhCrypt;

void bh_crypt_init(BhCrypt *c, const char *password);
bh_u32 bh_crypt_crc_update(bh_u32 crc, bh_u8 b);
void bh_crypt_update(BhCrypt *c, bh_u8 plain);
bh_u8 bh_crypt_stream_byte(BhCrypt *c);
void bh_crypt_decrypt(BhCrypt *c, bh_u8 *buf, size_t len);
void bh_crypt_encrypt(BhCrypt *c, bh_u8 *buf, size_t len);

void bh_random_seed(bh_u32 seed);
bh_u8 bh_random_byte(void);

/* ---------------------------------------------------------------------- */
/* DOS time/date                                                          */
/* ---------------------------------------------------------------------- */

void bh_dos_now(bh_u16 *dtime, bh_u16 *ddate);
void bh_dos_format(bh_u16 dtime, bh_u16 ddate,
                   char *datebuf, size_t datecap,
                   char *timebuf, size_t timecap);
int bh_dos_compare(bh_u16 t1, bh_u16 d1, bh_u16 t2, bh_u16 d2);
void bh_set_file_time_attr(const char *path, bh_u16 dtime, bh_u16 ddate,
                           bh_u16 attr);

/* ---------------------------------------------------------------------- */
/* raw DEFLATE                                                            */
/* ---------------------------------------------------------------------- */

int bh_deflate(const bh_u8 *in, bh_u32 inlen,
               bh_u8 **out, bh_u32 *outlen, int level);
int bh_inflate(const bh_u8 *in, bh_u32 inlen,
               bh_u8 **out, bh_u32 *outlen, bh_u32 expected);

/* ---------------------------------------------------------------------- */
/* little endian helpers                                                  */
/* ---------------------------------------------------------------------- */

bh_u16 bh_get16(const bh_u8 *p);
bh_u32 bh_get32(const bh_u8 *p);
void bh_put16(bh_u8 *p, bh_u16 v);
void bh_put32(bh_u8 *p, bh_u32 v);

#endif /* BH_H */

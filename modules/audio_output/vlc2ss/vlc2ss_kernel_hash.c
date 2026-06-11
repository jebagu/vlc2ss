#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vlc_common.h>

#include "vlc2ss_kernel_hash.h"

typedef struct {
    uint32_t h[8];
    uint64_t bits;
    uint8_t block[64];
    size_t used;
} vlc2ss_sha256_t;

static const uint32_t vlc2ss_sha256_k[64] = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U,
    0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U,
    0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU,
    0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U,
    0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U,
    0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U,
    0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U,
    0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U,
    0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U,
};

static uint32_t rotr32(uint32_t v, unsigned n)
{
    return (v >> n) | (v << (32 - n));
}

static uint32_t load_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void store_be64(uint8_t *p, uint64_t v)
{
    for (int i = 7; i >= 0; --i) {
        p[i] = (uint8_t)(v & 0xffU);
        v >>= 8;
    }
}

static void vlc2ss_sha256_init(vlc2ss_sha256_t *ctx)
{
    ctx->h[0] = 0x6a09e667U;
    ctx->h[1] = 0xbb67ae85U;
    ctx->h[2] = 0x3c6ef372U;
    ctx->h[3] = 0xa54ff53aU;
    ctx->h[4] = 0x510e527fU;
    ctx->h[5] = 0x9b05688cU;
    ctx->h[6] = 0x1f83d9abU;
    ctx->h[7] = 0x5be0cd19U;
    ctx->bits = 0;
    ctx->used = 0;
}

static void vlc2ss_sha256_transform(vlc2ss_sha256_t *ctx, const uint8_t block[64])
{
    uint32_t w[64];
    for (unsigned i = 0; i < 16; ++i)
        w[i] = load_be32(block + i * 4);
    for (unsigned i = 16; i < 64; ++i) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^
                      (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^
                      (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t a = ctx->h[0], b = ctx->h[1], c = ctx->h[2], d = ctx->h[3];
    uint32_t e = ctx->h[4], f = ctx->h[5], g = ctx->h[6], h = ctx->h[7];
    for (unsigned i = 0; i < 64; ++i) {
        uint32_t s1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t temp1 = h + s1 + ch + vlc2ss_sha256_k[i] + w[i];
        uint32_t s0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t temp2 = s0 + maj;
        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }

    ctx->h[0] += a;
    ctx->h[1] += b;
    ctx->h[2] += c;
    ctx->h[3] += d;
    ctx->h[4] += e;
    ctx->h[5] += f;
    ctx->h[6] += g;
    ctx->h[7] += h;
}

static void vlc2ss_sha256_update(vlc2ss_sha256_t *ctx, const void *data, size_t len)
{
    const uint8_t *p = data;
    ctx->bits += (uint64_t)len * 8U;
    while (len > 0) {
        size_t n = 64 - ctx->used;
        if (n > len)
            n = len;
        memcpy(ctx->block + ctx->used, p, n);
        ctx->used += n;
        p += n;
        len -= n;
        if (ctx->used == 64) {
            vlc2ss_sha256_transform(ctx, ctx->block);
            ctx->used = 0;
        }
    }
}

static void vlc2ss_sha256_finish(vlc2ss_sha256_t *ctx, uint8_t digest[32])
{
    ctx->block[ctx->used++] = 0x80U;
    if (ctx->used > 56) {
        memset(ctx->block + ctx->used, 0, 64 - ctx->used);
        vlc2ss_sha256_transform(ctx, ctx->block);
        ctx->used = 0;
    }
    memset(ctx->block + ctx->used, 0, 56 - ctx->used);
    store_be64(ctx->block + 56, ctx->bits);
    vlc2ss_sha256_transform(ctx, ctx->block);

    for (unsigned i = 0; i < 8; ++i) {
        digest[i * 4 + 0] = (uint8_t)(ctx->h[i] >> 24);
        digest[i * 4 + 1] = (uint8_t)(ctx->h[i] >> 16);
        digest[i * 4 + 2] = (uint8_t)(ctx->h[i] >> 8);
        digest[i * 4 + 3] = (uint8_t)ctx->h[i];
    }
}

static void digest_to_hex(const uint8_t digest[32],
                          char out_hex[VLC2SS_KERNEL_SHA256_HEX_SIZE])
{
    static const char hex[] = "0123456789abcdef";
    for (unsigned i = 0; i < 32; ++i) {
        out_hex[i * 2 + 0] = hex[digest[i] >> 4];
        out_hex[i * 2 + 1] = hex[digest[i] & 0xfU];
    }
    out_hex[64] = '\0';
}

void vlc2ss_kernel_sha256_bytes(const void *data, size_t len,
                            char out_hex[VLC2SS_KERNEL_SHA256_HEX_SIZE])
{
    vlc2ss_sha256_t ctx;
    uint8_t digest[32];
    vlc2ss_sha256_init(&ctx);
    vlc2ss_sha256_update(&ctx, data, len);
    vlc2ss_sha256_finish(&ctx, digest);
    digest_to_hex(digest, out_hex);
}

static int read_file_bytes(const char *path, uint8_t **out, size_t *out_len,
                           char *err, size_t errlen)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        snprintf(err, errlen, "failed to open %s", path);
        return VLC_EGENERIC;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        snprintf(err, errlen, "failed to seek %s", path);
        return VLC_EGENERIC;
    }
    long len = ftell(f);
    if (len < 0) {
        fclose(f);
        snprintf(err, errlen, "failed to size %s", path);
        return VLC_EGENERIC;
    }
    rewind(f);
    uint8_t *buf = malloc((size_t)len + 1);
    if (buf == NULL) {
        fclose(f);
        snprintf(err, errlen, "out of memory reading %s", path);
        return VLC_ENOMEM;
    }
    if (fread(buf, 1, (size_t)len, f) != (size_t)len) {
        free(buf);
        fclose(f);
        snprintf(err, errlen, "failed to read %s", path);
        return VLC_EGENERIC;
    }
    fclose(f);
    buf[len] = '\0';
    *out = buf;
    *out_len = (size_t)len;
    return VLC_SUCCESS;
}

static uint8_t *normalize_text_lf(const uint8_t *in, size_t len, size_t *out_len)
{
    uint8_t *out = malloc(len + 1);
    if (out == NULL)
        return NULL;
    size_t w = 0;
    for (size_t r = 0; r < len; ++r) {
        if (in[r] == '\r') {
            out[w++] = '\n';
            if (r + 1 < len && in[r + 1] == '\n')
                ++r;
        } else {
            out[w++] = in[r];
        }
    }
    out[w] = '\0';
    *out_len = w;
    return out;
}

static uint8_t *normalize_xml_semantic(const uint8_t *in, size_t len,
                                       size_t *out_len)
{
    uint8_t *lf = normalize_text_lf(in, len, &len);
    if (lf == NULL)
        return NULL;

    uint8_t *out = malloc(len + 1);
    if (out == NULL) {
        free(lf);
        return NULL;
    }
    size_t w = 0;
    bool pending_space = false;
    bool after_gt = true;
    for (size_t r = 0; r < len; ++r) {
        unsigned char c = lf[r];
        if (isspace(c)) {
            pending_space = !after_gt;
            continue;
        }
        if (c == '<' && w > 0 && out[w - 1] == ' ')
            --w;
        else if (pending_space && w > 0 && out[w - 1] != '<')
            out[w++] = ' ';
        out[w++] = c;
        after_gt = c == '>';
        pending_space = false;
    }
    if (w > 0 && out[w - 1] == ' ')
        --w;
    out[w] = '\0';
    *out_len = w;
    free(lf);
    return out;
}

int vlc2ss_kernel_sha256_file(const char *path, vlc2ss_kernel_hash_mode_t mode,
                          char out_hex[VLC2SS_KERNEL_SHA256_HEX_SIZE],
                          char *err, size_t errlen)
{
    uint8_t *bytes = NULL;
    size_t len = 0;
    int ret = read_file_bytes(path, &bytes, &len, err, errlen);
    if (ret != VLC_SUCCESS)
        return ret;

    uint8_t *normalized = NULL;
    size_t normalized_len = len;
    const void *data = bytes;
    if (mode == VLC2SS_KERNEL_HASH_TEXT_LF)
        normalized = normalize_text_lf(bytes, len, &normalized_len);
    else if (mode == VLC2SS_KERNEL_HASH_XML_SEMANTIC)
        normalized = normalize_xml_semantic(bytes, len, &normalized_len);

    if (mode != VLC2SS_KERNEL_HASH_RAW) {
        if (normalized == NULL) {
            free(bytes);
            snprintf(err, errlen, "out of memory normalizing %s", path);
            return VLC_ENOMEM;
        }
        data = normalized;
    }

    vlc2ss_kernel_sha256_bytes(data, normalized_len, out_hex);
    free(normalized);
    free(bytes);
    return VLC_SUCCESS;
}

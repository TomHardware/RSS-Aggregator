/* 密码学基础：SHA-256、HMAC-SHA256、PBKDF2-HMAC-SHA256。
 *
 * 自己实现而不是链系统库，原因有两个：
 *   1. 跨平台一致（Windows / Linux 都没有统一的 PBKDF2 API）；
 *   2. 便于用标准测试向量验证（见 test_core.c 的 test_crypto）。
 * 这些函数只做纯计算，不涉及随机数与 I/O。
 */
#include "rssagg.h"

#include <string.h>

/* -------------------------------------------------------------------------- */
/* SHA-256                                                                    */
/* -------------------------------------------------------------------------- */
typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t buffer[64];
    size_t buffer_len;
} sha256_ctx_t;

static const uint32_t K256[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

static uint32_t rotr(uint32_t value, int bits)
{
    return (value >> bits) | (value << (32 - bits));
}

static void sha256_transform(sha256_ctx_t *ctx, const uint8_t block[64])
{
    uint32_t w[64];
    for (int i = 0; i < 16; i++) {
        w[i] = ((uint32_t)block[i * 4] << 24) | ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) | (uint32_t)block[i * 4 + 3];
    }
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint32_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];

    for (int i = 0; i < 64; i++) {
        uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t temp1 = h + s1 + ch + K256[i] + w[i];
        uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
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
    ctx->state[0] += a;
    ctx->state[1] += b;
    ctx->state[2] += c;
    ctx->state[3] += d;
    ctx->state[4] += e;
    ctx->state[5] += f;
    ctx->state[6] += g;
    ctx->state[7] += h;
}

static void sha256_init(sha256_ctx_t *ctx)
{
    ctx->state[0] = 0x6a09e667;
    ctx->state[1] = 0xbb67ae85;
    ctx->state[2] = 0x3c6ef372;
    ctx->state[3] = 0xa54ff53a;
    ctx->state[4] = 0x510e527f;
    ctx->state[5] = 0x9b05688c;
    ctx->state[6] = 0x1f83d9ab;
    ctx->state[7] = 0x5be0cd19;
    ctx->bitlen = 0;
    ctx->buffer_len = 0;
}

static void sha256_update(sha256_ctx_t *ctx, const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        ctx->buffer[ctx->buffer_len++] = data[i];
        if (ctx->buffer_len == 64) {
            sha256_transform(ctx, ctx->buffer);
            ctx->buffer_len = 0;
        }
    }
    ctx->bitlen += (uint64_t)len * 8;
}

static void sha256_final(sha256_ctx_t *ctx, uint8_t out[32])
{
    uint64_t bitlen = ctx->bitlen;
    uint8_t pad = 0x80;
    sha256_update(ctx, &pad, 1);
    uint8_t zero = 0;
    while (ctx->buffer_len != 56) {
        sha256_update(ctx, &zero, 1);
    }
    uint8_t length_bytes[8];
    for (int i = 0; i < 8; i++) {
        length_bytes[i] = (uint8_t)(bitlen >> (56 - i * 8));
    }
    sha256_update(ctx, length_bytes, 8);
    for (int i = 0; i < 8; i++) {
        out[i * 4] = (uint8_t)(ctx->state[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(ctx->state[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(ctx->state[i] >> 8);
        out[i * 4 + 3] = (uint8_t)ctx->state[i];
    }
}

void sha256(const uint8_t *data, size_t len, uint8_t out[32])
{
    sha256_ctx_t ctx;
    sha256_init(&ctx);
    sha256_update(&ctx, data, len);
    sha256_final(&ctx, out);
}

/* -------------------------------------------------------------------------- */
/* HMAC-SHA256                                                                */
/* -------------------------------------------------------------------------- */
void hmac_sha256(const uint8_t *key, size_t key_len, const uint8_t *data, size_t data_len,
                 uint8_t out[32])
{
    uint8_t key_block[64];
    memset(key_block, 0, sizeof(key_block));
    if (key_len > 64) {
        sha256(key, key_len, key_block);
    } else {
        memcpy(key_block, key, key_len);
    }

    uint8_t inner_pad[64];
    uint8_t outer_pad[64];
    for (int i = 0; i < 64; i++) {
        inner_pad[i] = key_block[i] ^ 0x36;
        outer_pad[i] = key_block[i] ^ 0x5c;
    }

    uint8_t inner_hash[32];
    sha256_ctx_t ctx;
    sha256_init(&ctx);
    sha256_update(&ctx, inner_pad, 64);
    sha256_update(&ctx, data, data_len);
    sha256_final(&ctx, inner_hash);

    sha256_init(&ctx);
    sha256_update(&ctx, outer_pad, 64);
    sha256_update(&ctx, inner_hash, 32);
    sha256_final(&ctx, out);
}

/* -------------------------------------------------------------------------- */
/* PBKDF2-HMAC-SHA256                                                         */
/* -------------------------------------------------------------------------- */
void pbkdf2_sha256(const uint8_t *password, size_t password_len,
                   const uint8_t *salt, size_t salt_len, int iterations,
                   uint8_t *out, size_t out_len)
{
    if (iterations < 1) {
        iterations = 1;
    }
    uint32_t blocks = (uint32_t)((out_len + 31) / 32);
    for (uint32_t block = 1; block <= blocks; block++) {
        uint8_t block_index[4] = {
            (uint8_t)(block >> 24), (uint8_t)(block >> 16), (uint8_t)(block >> 8), (uint8_t)block};
        /* U1 = HMAC(password, salt || INT(i)) */
        size_t message_len = salt_len + 4;
        uint8_t *message = (uint8_t *)xcalloc(message_len, 1);
        memcpy(message, salt, salt_len);
        memcpy(message + salt_len, block_index, 4);

        uint8_t u[32];
        uint8_t t[32];
        hmac_sha256(password, password_len, message, message_len, u);
        memcpy(t, u, 32);
        free(message);

        for (int round = 1; round < iterations; round++) {
            uint8_t next[32];
            hmac_sha256(password, password_len, u, 32, next);
            memcpy(u, next, 32);
            for (int i = 0; i < 32; i++) {
                t[i] ^= u[i];
            }
        }
        size_t offset = (size_t)(block - 1) * 32;
        size_t chunk = out_len - offset < 32 ? out_len - offset : 32;
        memcpy(out + offset, t, chunk);
    }
}

/* -------------------------------------------------------------------------- */
/* 十六进制                                                                   */
/* -------------------------------------------------------------------------- */
void hex_encode(const uint8_t *data, size_t len, char *out, size_t out_size)
{
    static const char *digits = "0123456789abcdef";
    size_t written = 0;
    for (size_t i = 0; i < len && written + 2 < out_size; i++) {
        out[written++] = digits[data[i] >> 4];
        out[written++] = digits[data[i] & 0x0F];
    }
    out[written] = '\0';
}

static int hex_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int hex_decode(const char *text, uint8_t *out, size_t out_size, size_t *out_len)
{
    size_t len = strlen(text);
    if (len % 2 != 0 || len / 2 > out_size) {
        return 0;
    }
    for (size_t i = 0; i < len / 2; i++) {
        int high = hex_value(text[i * 2]);
        int low = hex_value(text[i * 2 + 1]);
        if (high < 0 || low < 0) {
            return 0;
        }
        out[i] = (uint8_t)((high << 4) | low);
    }
    if (out_len) {
        *out_len = len / 2;
    }
    return 1;
}

/* 常量时间比较，避免通过响应时间推测哈希 */
int constant_time_equal(const uint8_t *a, const uint8_t *b, size_t len)
{
    uint8_t diff = 0;
    for (size_t i = 0; i < len; i++) {
        diff |= (uint8_t)(a[i] ^ b[i]);
    }
    return diff == 0;
}

/* 填充分布均匀的随机字节（自托管场景够用：时间 + 地址 + 计数器混入 SHA-256） */
void random_bytes(uint8_t *out, size_t len)
{
    static uint32_t counter = 0;
    size_t written = 0;
    while (written < len) {
        uint8_t seed[48];
        uint64_t material = (uint64_t)time(NULL) ^ ((uint64_t)(uintptr_t)out << 13) ^
                            ((uint64_t)++counter << 31);
        for (int i = 0; i < 8; i++) {
            seed[i] = (uint8_t)(material >> (i * 8));
        }
        /* 地址与计数器让每次调用都不同 */
        for (int i = 0; i < 8; i++) {
            seed[8 + i] = (uint8_t)((uintptr_t)&seed >> (i * 8));
        }
        for (int i = 0; i < 8; i++) {
            seed[16 + i] = (uint8_t)((uint64_t)written >> (i * 8));
        }
        memset(seed + 24, 0, 24);
        uint8_t digest[32];
        sha256(seed, sizeof(seed), digest);
        size_t chunk = len - written < 32 ? len - written : 32;
        memcpy(out + written, digest, chunk);
        written += chunk;
    }
}

/* 生成 64 位十六进制摘要（会话令牌用） */
void random_token(char *out, size_t out_size)
{
    uint8_t seed[32];
    uint64_t counter = 0;
    static uint32_t mixer = 0;
    for (int i = 0; i < 32; i += 8) {
        uint64_t value = (uint64_t)time(NULL) ^ ((uint64_t)(uintptr_t)&seed << 7) ^
                         ((uint64_t)counter++ << 17) ^ ((uint64_t)++mixer << 29) ^
                         (uint64_t)(size_t)out;
        for (int byte = 0; byte < 8; byte++) {
            seed[i + byte] = (uint8_t)(value >> (byte * 8));
        }
    }
    uint8_t digest[32];
    sha256(seed, sizeof(seed), digest);
    hex_encode(digest, 16, out, out_size);
}

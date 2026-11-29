/*
 * OpenSSL engine for the Zhaoxin GMI SM3 and SM4 instructions.
 * Reconstructed against the VOS engine and OpenSSL-ZX-GMI 1.1.0e/1.2.
 * Licensed under the OpenSSL license. See COPYING.OpenSSL-1.1.
 */
#include <cpuid.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <openssl/crypto.h>
#include <openssl/engine.h>
#include <openssl/evp.h>
#include <openssl/modes.h>

enum {
    SM3_BLOCK_LENGTH = 64,
    SM3_DIGEST_LENGTH = 32,
    SM4_BLOCK_LENGTH = 16,
    SM4_KEY_LENGTH = 16,
    SM4_KEY_STORAGE = 128,
    SM4_CONTEXT_ALIGNMENT = 16,
    SM4_CONTROL_ALGORITHM = 0x20,
    SM4_CONTROL_DECRYPT = 1,
    GMI_CCS_BITS = 0x30
};

typedef struct {
    unsigned char digest[SM3_DIGEST_LENGTH];
    uint32_t bits_low, bits_high;
    unsigned char pending[SM3_BLOCK_LENGTH];
    unsigned int pending_len;
    unsigned int digest_len;
} GmiSm3;

typedef struct {
    unsigned char iv[SM4_BLOCK_LENGTH];
    uint32_t control;
    uint32_t reserved[3];
    unsigned char key[SM4_KEY_STORAGE];
} GmiSm4;

_Static_assert(offsetof(GmiSm3, pending) == 40, "SM3 data offset");
_Static_assert(sizeof(GmiSm3) == 112, "SM3 EVP context layout");
_Static_assert(offsetof(GmiSm4, control) == 16, "SM4 hardware control offset");
_Static_assert(offsetof(GmiSm4, key) == 32, "SM4 hardware key offset");
_Static_assert(sizeof(GmiSm4) == 160, "SM4 hardware context layout");

void gmi_reload_key(void);
void gmi_sm3_oneshot(void *digest, const void *data, size_t bytes);
void gmi_sm3_blocks(void *digest, const void *data, size_t blocks);
void gmi_sm4_encrypt(unsigned char *out, const unsigned char *in, GmiSm4 *state, size_t bytes);
void gmi_sm4_ecb_enc(const unsigned char *in, unsigned char *out, const void *key);

unsigned int zx_gmi_capability(void)
{
    unsigned int a, b, c, d;
    __cpuid(0, a, b, c, d);
    const int centaur = b == 0x746e6543 && d == 0x48727561 && c == 0x736c7561;
    const int shanghai = b == 0x68532020 && d == 0x68676e61 && c == 0x20206961;

    if (!centaur && !shanghai)
        return 0;
    __cpuid(0xc0000000, a, b, c, d);
    if (a < 0xc0000001)
        return 0;
    __cpuid(0xc0000001, a, b, c, d);
    return d | 0x10;
}

unsigned int get_cpu_fms(void)
{
    unsigned int a, b, c, d;
    __cpuid(1, a, b, c, d);
    return a;
}

static int gmi_init(ENGINE *engine)
{
    (void)engine;
    return (zx_gmi_capability() & GMI_CCS_BITS) == GMI_CCS_BITS;
}

static int gmi_sm3_init_ctx(EVP_MD_CTX *ctx)
{
    static const unsigned char initial[SM3_DIGEST_LENGTH] = {
        0x73, 0x80, 0x16, 0x6f, 0x49, 0x14, 0xb2, 0xb9,
        0x17, 0x24, 0x42, 0xd7, 0xda, 0x8a, 0x06, 0x00,
        0xa9, 0x6f, 0x30, 0xbc, 0x16, 0x31, 0x38, 0xaa,
        0xe3, 0x8d, 0xee, 0x4d, 0xb0, 0xfb, 0x0e, 0x4e
    };
    GmiSm3 *state = EVP_MD_CTX_md_data(ctx);

    memset(state, 0, sizeof(*state));
    memcpy(state->digest, initial, sizeof(initial));
    state->digest_len = SM3_DIGEST_LENGTH;
    return 1;
}

static int gmi_sm3_update_ctx(EVP_MD_CTX *ctx, const void *input, size_t len)
{
    GmiSm3 *state = EVP_MD_CTX_md_data(ctx);
    const unsigned char *in = input;

    if (len == 0)
        return 1;

    const uint32_t next_low = state->bits_low + ((uint32_t)len << 3);
    state->bits_high += (uint32_t)(len >> 29) + (next_low < state->bits_low);
    state->bits_low = next_low;

    if (state->pending_len != 0) {
        const size_t missing = SM3_BLOCK_LENGTH - state->pending_len;
        if (len < missing) {
            memcpy(state->pending + state->pending_len, in, len);
            state->pending_len += (unsigned int)len;
            return 1;
        }
        memcpy(state->pending + state->pending_len, in, missing);
        gmi_sm3_blocks(state->digest, state->pending, 1);
        memset(state->pending, 0, sizeof(state->pending));
        state->pending_len = 0;
        in += missing;
        len -= missing;
    }

    const size_t blocks = len / SM3_BLOCK_LENGTH;
    if (blocks != 0) {
        gmi_sm3_blocks(state->digest, in, blocks);
        in += blocks * SM3_BLOCK_LENGTH;
        len %= SM3_BLOCK_LENGTH;
    }
    if (len != 0) {
        memcpy(state->pending, in, len);
        state->pending_len = (unsigned int)len;
    }
    return 1;
}

static int gmi_sm3_final_ctx(EVP_MD_CTX *ctx, unsigned char *out)
{
    GmiSm3 *state = EVP_MD_CTX_md_data(ctx);
    size_t used = state->pending_len;
    unsigned char *data = state->pending;

    data[used++] = 0x80;
    if (used > SM3_BLOCK_LENGTH - 8) {
        memset(data + used, 0, SM3_BLOCK_LENGTH - used);
        gmi_sm3_blocks(state->digest, data, 1);
        used = 0;
    }
    memset(data + used, 0, SM3_BLOCK_LENGTH - 8 - used);
    for (unsigned int i = 0; i < 4; i++) {
        data[56 + i] = (unsigned char)(state->bits_high >> (24 - 8 * i));
        data[60 + i] = (unsigned char)(state->bits_low >> (24 - 8 * i));
    }
    gmi_sm3_blocks(state->digest, data, 1);
    state->pending_len = 0;
    memset(data, 0, SM3_BLOCK_LENGTH);
    memcpy(out, state->digest, state->digest_len);
    return 1;
}

static EVP_MD *sm3_method;
static CRYPTO_ONCE digest_once = CRYPTO_ONCE_STATIC_INIT;

static void init_digest_method(void)
{
    EVP_MD *method = EVP_MD_meth_new(NID_sm3, NID_sm3WithRSAEncryption);

    if (method != NULL
        && EVP_MD_meth_set_result_size(method, SM3_DIGEST_LENGTH)
        && EVP_MD_meth_set_input_blocksize(method, SM3_BLOCK_LENGTH)
        && EVP_MD_meth_set_app_datasize(method, sizeof(GmiSm3) + sizeof(void *))
        && EVP_MD_meth_set_flags(method, EVP_MD_FLAG_DIGALGID_ABSENT)
        && EVP_MD_meth_set_init(method, gmi_sm3_init_ctx)
        && EVP_MD_meth_set_update(method, gmi_sm3_update_ctx)
        && EVP_MD_meth_set_final(method, gmi_sm3_final_ctx)) {
        sm3_method = method;
        return;
    }
    EVP_MD_meth_free(method);
}

static int gmi_digests(ENGINE *engine, const EVP_MD **out, const int **nids, int nid)
{
    (void)engine;
    static const int digest_nids[] = {NID_sm3, 0};

    if (out == NULL) {
        *nids = digest_nids;
        return 1;
    }
    *out = NULL;
    if (nid != NID_sm3 || !CRYPTO_THREAD_run_once(&digest_once, init_digest_method))
        return 0;
    *out = sm3_method;
    return *out != NULL;
}

static GmiSm4 *sm4_state(EVP_CIPHER_CTX *ctx)
{
    const uintptr_t addr = (uintptr_t)EVP_CIPHER_CTX_get_cipher_data(ctx);
    return (GmiSm4 *)((addr + SM4_CONTEXT_ALIGNMENT - 1) & ~(uintptr_t)(SM4_CONTEXT_ALIGNMENT - 1));
}

static int gmi_sm4_init_key(EVP_CIPHER_CTX *ctx, const unsigned char *key,
                            const unsigned char *iv, int encrypt)
{
    (void)encrypt;
    if (key == NULL)
        return 0;

    const unsigned long mode = EVP_CIPHER_flags(EVP_CIPHER_CTX_cipher(ctx)) & EVP_CIPH_MODE;
    GmiSm4 *state = sm4_state(ctx);

    memset(state, 0, sizeof(*state));
    state->control = (1U << (mode - 1)) << 6 | SM4_CONTROL_ALGORITHM;
    if (mode != EVP_CIPH_OFB_MODE && mode != EVP_CIPH_CTR_MODE
        && !EVP_CIPHER_CTX_encrypting(ctx))
        state->control |= SM4_CONTROL_DECRYPT;
    if (iv != NULL)
        memcpy(state->iv, iv, sizeof(state->iv));
    memcpy(state->key, key, SM4_KEY_LENGTH);
    gmi_reload_key();
    return 1;
}

static int sm4_ecb(EVP_CIPHER_CTX *ctx, unsigned char *out, const unsigned char *in, size_t len)
{
    if (len % SM4_BLOCK_LENGTH != 0)
        return 0;
    if (len != 0)
        gmi_sm4_encrypt(out, in, sm4_state(ctx), len);
    return 1;
}

static int sm4_with_iv(EVP_CIPHER_CTX *ctx, unsigned char *out, const unsigned char *in, size_t len)
{
    if (len % SM4_BLOCK_LENGTH != 0)
        return 0;

    if (len != 0) {
        GmiSm4 *state = sm4_state(ctx);
        memcpy(state->iv, EVP_CIPHER_CTX_iv(ctx), sizeof(state->iv));
        gmi_sm4_encrypt(out, in, state, len);
        memcpy(EVP_CIPHER_CTX_iv_noconst(ctx), state->iv, sizeof(state->iv));
    }
    return 1;
}

static int sm4_use_ecb_for_streams(void)
{
    const unsigned int fms = get_cpu_fms();
    const unsigned int family = (fms >> 8) & 0xf;
    const unsigned int model = (fms >> 4) & 0xf;

    return family == 6 && (model == 9 || model == 15);
}

static int sm4_cfb(EVP_CIPHER_CTX *ctx, unsigned char *out, const unsigned char *in, size_t len)
{
    int used = EVP_CIPHER_CTX_num(ctx);

    if (!sm4_use_ecb_for_streams() && used == 0 && len % SM4_BLOCK_LENGTH == 0)
        return sm4_with_iv(ctx, out, in, len);
    CRYPTO_cfb128_encrypt(in, out, len, sm4_state(ctx)->key, EVP_CIPHER_CTX_iv_noconst(ctx),
                          &used, EVP_CIPHER_CTX_encrypting(ctx), gmi_sm4_ecb_enc);
    EVP_CIPHER_CTX_set_num(ctx, used);
    return 1;
}

static int sm4_ofb(EVP_CIPHER_CTX *ctx, unsigned char *out, const unsigned char *in, size_t len)
{
    int used = EVP_CIPHER_CTX_num(ctx);

    if (!sm4_use_ecb_for_streams() && used == 0 && len % SM4_BLOCK_LENGTH == 0)
        return sm4_with_iv(ctx, out, in, len);
    CRYPTO_ofb128_encrypt(in, out, len, sm4_state(ctx)->key, EVP_CIPHER_CTX_iv_noconst(ctx),
                          &used, gmi_sm4_ecb_enc);
    EVP_CIPHER_CTX_set_num(ctx, used);
    return 1;
}

/* The CTR instruction only advances the low 16 bits of its counter. */
static void sm4_ctr_blocks(const unsigned char *in, unsigned char *out, size_t blocks,
                           const void *key_state, const unsigned char ivec[16])
{
    GmiSm4 *state = (GmiSm4 *)key_state;
    unsigned char counter[SM4_BLOCK_LENGTH];

    memcpy(counter, ivec, sizeof(counter));
    while (blocks != 0) {
        unsigned int low = (unsigned int)counter[14] * 256 + counter[15];
        size_t limit = 0x10000U - low;
        size_t chunk = blocks < 0x8000 ? blocks : 0x8000;
        if (chunk > limit)
            chunk = limit;
        const size_t bytes = chunk * SM4_BLOCK_LENGTH;
        memcpy(state->iv, counter, sizeof(state->iv));
        gmi_sm4_encrypt(out, in, state, bytes);
        low += (unsigned int)chunk;
        counter[14] = (unsigned char)(low >> 8);
        counter[15] = (unsigned char)low;
        if (low == 0x10000U) {
            for (int i = 13; i >= 0 && ++counter[i] == 0; i--)
                ;
        }
        blocks -= chunk;
        in += bytes;
        out += bytes;
    }
}

static int sm4_ctr(EVP_CIPHER_CTX *ctx, unsigned char *out, const unsigned char *in, size_t len)
{
    GmiSm4 *state = sm4_state(ctx);
    unsigned int used = (unsigned int)EVP_CIPHER_CTX_num(ctx);
    unsigned char *iv = EVP_CIPHER_CTX_iv_noconst(ctx);
    unsigned char *buffer = EVP_CIPHER_CTX_buf_noconst(ctx);

    if (sm4_use_ecb_for_streams())
        CRYPTO_ctr128_encrypt(in, out, len, state->key, iv, buffer, &used, gmi_sm4_ecb_enc);
    else
        CRYPTO_ctr128_encrypt_ctr32(in, out, len, state, iv, buffer, &used, sm4_ctr_blocks);
    EVP_CIPHER_CTX_set_num(ctx, (int)used);
    return 1;
}

typedef struct {
    int block_size;
    unsigned long mode;
    int (*cipher)(EVP_CIPHER_CTX *, unsigned char *, const unsigned char *, size_t);
} Sm4Method;

static const int cipher_nids[] = {
    NID_sm4_ecb, NID_sm4_cbc, NID_sm4_cfb128, NID_sm4_ofb128, NID_sm4_ctr, 0
};
static const Sm4Method cipher_specs[] = {
    {SM4_BLOCK_LENGTH, EVP_CIPH_ECB_MODE, sm4_ecb},
    {SM4_BLOCK_LENGTH, EVP_CIPH_CBC_MODE, sm4_with_iv},
    {1, EVP_CIPH_CFB_MODE, sm4_cfb},
    {1, EVP_CIPH_OFB_MODE, sm4_ofb},
    {1, EVP_CIPH_CTR_MODE, sm4_ctr},
};
_Static_assert(sizeof(cipher_nids) / sizeof(cipher_nids[0]) ==
               sizeof(cipher_specs) / sizeof(cipher_specs[0]) + 1, "SM4 NID table");

static EVP_CIPHER *cipher_methods[sizeof(cipher_specs) / sizeof(cipher_specs[0])];
static CRYPTO_ONCE cipher_once = CRYPTO_ONCE_STATIC_INIT;

static void init_cipher_methods(void)
{
    for (size_t i = 0; i < sizeof(cipher_methods) / sizeof(cipher_methods[0]); i++) {
        const Sm4Method *spec = &cipher_specs[i];
        EVP_CIPHER *method = EVP_CIPHER_meth_new(cipher_nids[i], spec->block_size, SM4_KEY_LENGTH);

        if (method != NULL
            && EVP_CIPHER_meth_set_iv_length(method, SM4_BLOCK_LENGTH)
            && EVP_CIPHER_meth_set_flags(method, spec->mode)
            && EVP_CIPHER_meth_set_init(method, gmi_sm4_init_key)
            && EVP_CIPHER_meth_set_do_cipher(method, spec->cipher)
            && EVP_CIPHER_meth_set_impl_ctx_size(method, sizeof(GmiSm4) + SM4_CONTEXT_ALIGNMENT)
            && EVP_CIPHER_meth_set_set_asn1_params(method, EVP_CIPHER_set_asn1_iv)
            && EVP_CIPHER_meth_set_get_asn1_params(method, EVP_CIPHER_get_asn1_iv)) {
            cipher_methods[i] = method;
        } else {
            EVP_CIPHER_meth_free(method);
        }
    }
}

static int gmi_ciphers(ENGINE *engine, const EVP_CIPHER **out, const int **nids, int nid)
{
    (void)engine;
    if (out == NULL) {
        *nids = cipher_nids;
        return sizeof(cipher_methods) / sizeof(cipher_methods[0]);
    }
    *out = NULL;
    for (size_t i = 0; i < sizeof(cipher_methods) / sizeof(cipher_methods[0]); i++) {
        if (cipher_nids[i] == nid) {
            if (!CRYPTO_THREAD_run_once(&cipher_once, init_cipher_methods))
                return 0;
            *out = cipher_methods[i];
            return *out != NULL;
        }
    }
    return 0;
}

static int gmi_bind(ENGINE *engine, const char *id)
{
    if (id != NULL && strcmp(id, "gmi") != 0)
        return 0;

    const int available = gmi_init(engine);
    return ENGINE_set_id(engine, "gmi")
        && ENGINE_set_name(engine, available ? "ZhaoXin GMI (CCS)" : "ZhaoXin GMI (no-CCS)")
        && ENGINE_set_init_function(engine, gmi_init)
        && (!available || (ENGINE_set_ciphers(engine, gmi_ciphers)
                            && ENGINE_set_digests(engine, gmi_digests)));
}

IMPLEMENT_DYNAMIC_BIND_FN(gmi_bind)
IMPLEMENT_DYNAMIC_CHECK_FN()

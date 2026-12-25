// Copies the game's files out of a .zip that the player picked.
#include "launcher.h"
#include <ctype.h>
#include <stdlib.h>

// ---- Inflate (RFC 1951) -----------------------------------------------------

typedef struct { const u8 *in; u32 size, at, bits; int count, bad; } Bits;
typedef struct { u16 count[16], symbol[288]; } Huffman;

static int take(Bits *b, int n) {
    while (b->count < n) {
        if (b->at >= b->size) { b->bad = 1; return 0; }
        b->bits |= (u32)b->in[b->at++] << b->count;
        b->count += 8;
    }
    int v = b->bits & ((1u << n) - 1);
    b->bits >>= n;
    b->count -= n;
    return v;
}

static void build(Huffman *h, const u8 *lengths, int n) {
    u16 at[16] = {0};
    memset(h->count, 0, sizeof h->count);
    for (int i = 0; i < n; i++) h->count[lengths[i]]++;
    h->count[0] = 0;
    for (int i = 1; i < 16; i++) at[i] = at[i - 1] + h->count[i - 1];
    for (int i = 0; i < n; i++) if (lengths[i]) h->symbol[at[lengths[i]]++] = (u16)i;
}

static int decode(Bits *b, const Huffman *h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; len++) {
        code |= take(b, 1);
        int count = h->count[len];
        if (code - count < first) return h->symbol[index + code - first];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    b->bad = 1;
    return 256;
}

static int inflate(const u8 *in, u32 in_size, u8 *out, u32 out_size) {
    static const u16 len_base[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const u8 len_bits[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const u16 far_base[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const u8 order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    Bits b = {in, in_size, 0, 0, 0, 0};
    u32 n = 0;
    for (int last = 0; !last && !b.bad;) {
        last = take(&b, 1);
        int type = take(&b, 2);
        if (type == 0) {
            b.bits = 0;
            b.count = 0;
            if (b.at + 4 > in_size) return 0;
            u32 len = in[b.at] | in[b.at + 1] << 8;
            b.at += 4;
            if (len > in_size - b.at || len > out_size - n) return 0;
            memcpy(out + n, in + b.at, len);
            b.at += len;
            n += len;
            continue;
        }
        if (type == 3) return 0;
        Huffman codes, fars;
        u8 lengths[320] = {0};
        int codes_n = 288, fars_n = 30;
        if (type == 1) {
            for (int i = 0; i < 288; i++) lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            for (int i = 0; i < 30; i++) lengths[288 + i] = 5;
        } else {
            codes_n = take(&b, 5) + 257;
            fars_n = take(&b, 5) + 1;
            int m = take(&b, 4) + 4;
            if (codes_n > 286 || fars_n > 30) return 0;
            for (int i = 0; i < m; i++) lengths[order[i]] = (u8)take(&b, 3);
            build(&codes, lengths, 19);
            memset(lengths, 0, sizeof lengths);
            for (int i = 0; i < codes_n + fars_n && !b.bad;) {
                int s = decode(&b, &codes);
                if (s < 16) { lengths[i++] = (u8)s; continue; }
                int prev = 0, times;
                if (s == 16) {
                    if (!i) return 0;
                    prev = lengths[i - 1];
                    times = 3 + take(&b, 2);
                } else times = s == 17 ? 3 + take(&b, 3) : 11 + take(&b, 7);
                if (i + times > codes_n + fars_n) return 0;
                while (times--) lengths[i++] = (u8)prev;
            }
        }
        build(&codes, lengths, codes_n);
        build(&fars, lengths + codes_n, fars_n);
        while (!b.bad) {
            int s = decode(&b, &codes);
            if (s == 256) break;
            if (s < 256) {
                if (n >= out_size) return 0;
                out[n++] = (u8)s;
                continue;
            }
            if (s > 285) return 0;
            u32 len = len_base[s - 257] + take(&b, len_bits[s - 257]);
            int f = decode(&b, &fars);
            if (b.bad || f > 29) return 0;
            u32 far = far_base[f] + take(&b, f < 4 ? 0 : f / 2 - 1);
            if (far > n || len > out_size - n) return 0;
            for (; len--; n++) out[n] = out[n - far];
        }
    }
    return !b.bad && n == out_size;
}

static u32 crc32(const u8 *p, u32 n) {
    u32 c = ~0u;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & -(c & 1));
    }
    return ~c;
}

// ---- The archive ------------------------------------------------------------

static u32 le16(const u8 *p) { return p[0] | p[1] << 8; }
static u32 le32(const u8 *p) { return le16(p) | le16(p + 2) << 16; }

static int same_name(const u8 *a, u32 len, const char *b) {
    for (u32 i = len; i-- > 0;) if (a[i] == '/' || a[i] == '\\') { a += i + 1; len -= i + 1; break; }
    if (len != strlen(b)) return 0;
    for (u32 i = 0; i < len; i++) if (toupper(a[i]) != toupper((u8)b[i])) return 0;
    return 1;
}

// Unpacks one file, whatever folder it is in. Returns 0 if it is missing or damaged.
static u8 *unpack(const u8 *z, u32 size, const char *name, u32 *out_size) {
    u32 end = size;
    for (u32 i = 22; i <= size && i < 66000; i++) if (le32(z + size - i) == 0x06054B50) { end = size - i; break; }
    if (end == size) return NULL;
    u32 at = le32(z + end + 16), n = le16(z + end + 10);
    while (n-- && at <= size && size - at >= 46 && le32(z + at) == 0x02014B50) {
        u32 method = le16(z + at + 10), crc = le32(z + at + 16), packed = le32(z + at + 20), full = le32(z + at + 24);
        u32 len = le16(z + at + 28), skip = le16(z + at + 30) + le16(z + at + 32), local = le32(z + at + 42);
        if (len > size - at - 46) return NULL;
        if (!same_name(z + at + 46, len, name)) { at += 46 + len + skip; continue; }
        if (local > size || size - local < 30 || full > 64 << 20) return NULL;
        u32 from = local + 30 + le16(z + local + 26) + le16(z + local + 28);
        if (from > size || packed > size - from) return NULL;
        u8 *out = malloc(full + 1);
        if (!out) return NULL;
        int ok = method == 8 ? inflate(z + from, packed, out, full) : method == 0 && packed == full;
        if (ok && method == 0) memcpy(out, z + from, full);
        if (!ok || crc32(out, full) != crc) { free(out); return NULL; }
        *out_size = full;
        return out;
    }
    return NULL;
}

int zip_import(const char *zip, const char *dir) {
    FILE *f = fopen(zip, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    rewind(f);
    u8 *z = size > 22 && size < 256l << 20 ? malloc(size) : NULL;
    int ok = z && fread(z, 1, size, f) == (size_t)size;
    fclose(f);
    // First everything into memory, so that a bad archive leaves nothing half done.
    u8 *data[GAME_FILES] = {0};
    u32 sizes[GAME_FILES];
    for (int i = 0; ok && i < GAME_FILES; i++) ok = (data[i] = unpack(z, (u32)size, game_files[i], &sizes[i])) != NULL;
    int other = ok && !known_program(data[GAME_FILES - 1], sizes[GAME_FILES - 1]);      // MAIN.EXE
    if (other) ok = 0;
    for (int i = 0; i < GAME_FILES; i++) {
        char path[1100];
        snprintf(path, sizeof path, "%s/%s", dir, game_files[i]);
        FILE *o = ok ? fopen(path, "wb") : NULL;
        if (ok) ok = o && fwrite(data[i], 1, sizes[i], o) == sizes[i];
        if (o && fclose(o)) ok = 0;
        free(data[i]);
    }
    free(z);
    return other ? -1 : ok;
}

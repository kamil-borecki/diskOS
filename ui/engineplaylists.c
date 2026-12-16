/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Engine DJ playlists on the Disc: pure planning helpers (chain order, names, member hash). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engineplaylists.h"

static int cmp_i64(const void *a, const void *b){
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return x < y ? -1 : x > y;
}

static void ascending(const epl_link *items, size_t n, int64_t *out){
    for(size_t i = 0; i < n; i++) out[i] = items[i].id;
    qsort(out, n, sizeof *out, cmp_i64);
}

int epl_chain_order(const epl_link *items, size_t n, int64_t *out){
    if(n == 0) return 1;
    size_t tail = n, tails = 0;
    for(size_t i = 0; i < n; i++) if(items[i].next == 0){ tail = i; tails++; }
    if(tails != 1) goto broken;
    /* Walk back from the tail; predecessor of X is the item whose next == X. A step that finds
     * none or more than one predecessor, or runs past n steps, means a broken chain. */
    size_t cur = tail;
    for(size_t k = n; k-- > 0;){
        out[k] = items[cur].id;
        if(k == 0) break;
        size_t pred = n, found = 0;
        for(size_t j = 0; j < n; j++) if(items[j].next == items[cur].id){ pred = j; found++; }
        if(found != 1) goto broken;
        cur = pred;
    }
    /* All n slots were filled by n distinct predecessor steps only if ids are distinct; verify. */
    int64_t *chk = malloc(n * sizeof *chk), *asc = malloc(n * sizeof *asc);
    int ok = 0;
    if(chk && asc){
        memcpy(chk, out, n * sizeof *chk);
        qsort(chk, n, sizeof *chk, cmp_i64);
        ascending(items, n, asc);
        ok = memcmp(chk, asc, n * sizeof *chk) == 0;
        for(size_t i = 1; ok && i < n; i++) if(chk[i] == chk[i - 1]) ok = 0;
    }
    free(chk); free(asc);
    if(ok) return 1;
broken:
    ascending(items, n, out);
    return 0;
}

void epl_utf8_cut(char *s, size_t max){
    size_t len = strlen(s);
    if(len <= max) return;
    while(max > 0 && ((unsigned char)s[max] & 0xC0) == 0x80) max--;
    s[max] = 0;
}

int epl_join_path(const char *const *titles, size_t n, char *out, size_t cap){
    if(cap == 0) return 0;
    size_t len = 0;
    for(size_t i = 0; i < n; i++){
        const char *t = titles[i] ? titles[i] : "";
        size_t a = 0, b = strlen(t);
        while(a < b && (t[a] == ' ' || t[a] == '\t' || t[a] == '\n' || t[a] == '\r' || t[a] == '\v' || t[a] == '\f')) a++;
        while(b > a && (t[b-1] == ' ' || t[b-1] == '\t' || t[b-1] == '\n' || t[b-1] == '\r' || t[b-1] == '\v' || t[b-1] == '\f')) b--;
        const char *p = t + a; size_t pl = b - a;
        if(pl == 0){ p = "Untitled"; pl = 8; }
        size_t sep = i ? 3 : 0;
        if(len + sep + pl + 1 > cap){ out[0] = 0; return 0; }
        if(sep){ memcpy(out + len, " / ", 3); len += 3; }
        memcpy(out + len, p, pl); len += pl;
    }
    out[len] = 0;
    return 1;
}

/* Copy base cut to EPL_NAME_MAX bytes at a character boundary. The copy keeps a few bytes past the
 * limit so the cut sees whether the next byte continues a character. */
static void make_key(const char *base, char key[EPL_NAME_MAX + 5]){
    size_t l = strnlen(base, EPL_NAME_MAX + 4);
    memcpy(key, base, l);
    key[l] = 0;
    epl_utf8_cut(key, EPL_NAME_MAX);
}

void epl_make_names(epl_name_in *items, size_t n, const char *const *disc_names, size_t nd){
    for(size_t i = 0; i < n; i++){
        char key[EPL_NAME_MAX + 5], other[EPL_NAME_MAX + 5];
        make_key(items[i].base, key);
        size_t rank = 1;
        for(size_t j = 0; j < n; j++){
            if(j == i || items[j].list_id >= items[i].list_id) continue;
            make_key(items[j].base, other);
            if(ed_fold_cmp(key, other) == 0) rank++;
        }
        int clash = 0;
        for(size_t j = 0; j < nd && !clash; j++)
            if(disc_names[j] && ed_fold_cmp(key, disc_names[j]) == 0) clash = 1;
        char suffix[32] = "";
        size_t sl = 0;
        if(clash) sl += (size_t)snprintf(suffix + sl, sizeof suffix - sl, " (Engine)");
        if(rank >= 2) snprintf(suffix + sl, sizeof suffix - sl, " (%zu)", rank);
        sl = strlen(suffix);
        epl_utf8_cut(key, EPL_NAME_MAX - sl);
        memcpy(items[i].name, key, strlen(key));
        memcpy(items[i].name + strlen(key), suffix, sl + 1);
    }
}

void epl_hash_paths(const char *const *paths, size_t n, char out[EPL_HASH_LEN + 1]){
    uint64_t h = 0xcbf29ce484222325ULL;
    for(size_t i = 0; i < n; i++){
        for(const unsigned char *p = (const unsigned char *)paths[i]; *p; p++){ h ^= *p; h *= 0x100000001b3ULL; }
        h ^= 0x0A; h *= 0x100000001b3ULL;
    }
    snprintf(out, EPL_HASH_LEN + 1, "%016llx", (unsigned long long)h);
}

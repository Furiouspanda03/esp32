#pragma once
/*
 * Minimal JSON builder – no heap allocation beyond the caller-supplied buffer.
 * All functions append to a fixed buffer and return the updated write pointer.
 * Usage:
 *   char buf[2048]; char *p = buf;
 *   p = jb_obj_open(p);
 *   p = jb_str(p, "key", "value");
 *   p = jb_num(p, "count", 42);
 *   p = jb_obj_close(p);
 *   *p = '\0';
 *   httpd_resp_sendstr(req, buf);
 */

#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>

/* Track whether we need a comma before the next element */
#define JB_MAX_DEPTH 8
typedef struct { char *buf; bool need_comma[JB_MAX_DEPTH]; int depth; } jb_t;

static inline jb_t jb_init(char *buf) {
    jb_t j = { .buf = buf, .depth = 0 };
    return j;
}

static inline void _jb_comma(jb_t *j) {
    if (j->depth > 0 && j->need_comma[j->depth-1]) {
        *j->buf++ = ',';
    } else if (j->depth > 0) {
        j->need_comma[j->depth-1] = true;
    }
}

static inline void jb_obj_open(jb_t *j) {
    _jb_comma(j);
    *j->buf++ = '{';
    if (j->depth < JB_MAX_DEPTH) { j->need_comma[j->depth] = false; j->depth++; }
}

static inline void jb_obj_close(jb_t *j) {
    if (j->depth > 0) j->depth--;
    *j->buf++ = '}';
}

static inline void jb_arr_open(jb_t *j) {
    _jb_comma(j);
    *j->buf++ = '[';
    if (j->depth < JB_MAX_DEPTH) { j->need_comma[j->depth] = false; j->depth++; }
}

static inline void jb_arr_close(jb_t *j) {
    if (j->depth > 0) j->depth--;
    *j->buf++ = ']';
}

static inline void _jb_key(jb_t *j, const char *key) {
    _jb_comma(j);
    j->buf += sprintf(j->buf, "\"%s\":", key);
}

static inline void _jb_esc_str(jb_t *j, const char *s) {
    *j->buf++ = '"';
    for (; s && *s; s++) {
        if (*s == '"' || *s == '\\') *j->buf++ = '\\';
        if (*s >= 0x20) *j->buf++ = *s;
    }
    *j->buf++ = '"';
}

static inline void jb_str(jb_t *j, const char *key, const char *val) {
    _jb_key(j, key); _jb_esc_str(j, val);
}

static inline void jb_num(jb_t *j, const char *key, long long val) {
    _jb_key(j, key);
    j->buf += sprintf(j->buf, "%lld", val);
}

static inline void jb_dbl(jb_t *j, const char *key, double val) {
    _jb_key(j, key);
    j->buf += sprintf(j->buf, "%.2f", val);
}

static inline void jb_bool(jb_t *j, const char *key, bool val) {
    _jb_key(j, key);
    j->buf += sprintf(j->buf, "%s", val ? "true" : "false");
}

/* For arrays: append a value without a key */
static inline void jb_arr_str(jb_t *j, const char *val) {
    _jb_comma(j);
    if (j->depth > 0) j->need_comma[j->depth-1] = true;
    _jb_esc_str(j, val);
}

static inline void jb_arr_num(jb_t *j, long long val) {
    _jb_comma(j);
    if (j->depth > 0) j->need_comma[j->depth-1] = true;
    j->buf += sprintf(j->buf, "%lld", val);
}

static inline void jb_arr_obj_open(jb_t *j) { jb_obj_open(j); }

static inline void jb_finish(jb_t *j) { *j->buf = '\0'; }

/* Convenience: get length of built JSON */
static inline size_t jb_len(const jb_t *j, const char *base) {
    return (size_t)(j->buf - base);
}

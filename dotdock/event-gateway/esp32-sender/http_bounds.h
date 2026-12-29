#pragma once
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#define DD_BODY_CAP 2048u
#define DD_HEADER_CAP 4096u
/* Experimental, offline-tested only; no DNS, socket, identity or event verification here. */
bool dd_make_post(char *out,size_t cap,size_t *out_len,const char *host,const char *trusted_host,
                  const char *path,const char *trusted_path,size_t body_size);
bool dd_read_response(const uint8_t *wire,size_t size,size_t *body_offset,size_t *body_length);
/* The Site signs once. Device accepts an opaque signature, never the signing key.
 * The caller must enforce exact owner binding, deadline and body integrity. */
bool dd_make_signed_post(char *out,size_t cap,size_t *out_len,
  const char *host,const char *trusted_host,const char *path,const char *trusted_path,
  size_t body_size,const char *id,const char *timestamp,const char *signature,const char *subscription);

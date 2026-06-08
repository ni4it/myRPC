/* proto.c - myRPC shared protocol and transport implementation.

   Copyright (C) 2025 myRPC project.

   A deliberately small, dependency-free JSON encoder/decoder limited to
   the two flat objects used by the protocol.  This avoids pulling an
   external library into the deb package while still escaping special
   characters (quotes, backslashes, control chars) correctly.  */

#include "proto.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <arpa/inet.h>

/* --- JSON string escaping ----------------------------------------------- */

/* Append SRC to *dst, escaping for JSON.  *dst is realloc()ed as needed,
   *cap is the capacity and *len the current length.  Returns 0 / -1.  */
static int
append_escaped (char **dst, size_t *cap, size_t *len, const char *src)
{
  for (const char *p = src; *p != '\0'; ++p)
    {
      char tmp[8];
      const char *seq;
      size_t n;

      switch (*p)
        {
        case '"':  seq = "\\\""; n = 2; break;
        case '\\': seq = "\\\\"; n = 2; break;
        case '\b': seq = "\\b";  n = 2; break;
        case '\f': seq = "\\f";  n = 2; break;
        case '\n': seq = "\\n";  n = 2; break;
        case '\r': seq = "\\r";  n = 2; break;
        case '\t': seq = "\\t";  n = 2; break;
        default:
          if ((unsigned char) *p < 0x20)
            {
              snprintf (tmp, sizeof tmp, "\\u%04x", (unsigned char) *p);
              seq = tmp;
              n = 6;
            }
          else
            {
              tmp[0] = *p;
              tmp[1] = '\0';
              seq = tmp;
              n = 1;
            }
        }

      if (*len + n + 1 > *cap)
        {
          size_t ncap = (*cap + n + 1) * 2;
          char *tmp2 = realloc (*dst, ncap);
          if (tmp2 == NULL)
            return -1;
          *dst = tmp2;
          *cap = ncap;
        }
      memcpy (*dst + *len, seq, n);
      *len += n;
    }
  (*dst)[*len] = '\0';
  return 0;
}

char *
myrpc_encode_request (const char *login, const char *command)
{
  size_t cap = 64, len = 0;
  char *out = malloc (cap);
  if (out == NULL)
    return NULL;
  out[0] = '\0';

  const char *p1 = "{\"login\":\"";
  const char *p2 = "\",\"command\":\"";
  const char *p3 = "\"}";

#define PUT(lit)                                                        \
  do {                                                                  \
    size_t _n = strlen (lit);                                           \
    if (len + _n + 1 > cap) {                                           \
      size_t nc = (cap + _n + 1) * 2; char *t = realloc (out, nc);      \
      if (!t) { free (out); return NULL; } out = t; cap = nc; }         \
    memcpy (out + len, lit, _n); len += _n; out[len] = '\0';           \
  } while (0)

  PUT (p1);
  if (append_escaped (&out, &cap, &len, login) != 0) { free (out); return NULL; }
  PUT (p2);
  if (append_escaped (&out, &cap, &len, command) != 0) { free (out); return NULL; }
  PUT (p3);
#undef PUT
  return out;
}

char *
myrpc_encode_reply (int code, const char *result)
{
  size_t cap = 64, len = 0;
  char head[32];
  char *out = malloc (cap);
  if (out == NULL)
    return NULL;
  out[0] = '\0';

  snprintf (head, sizeof head, "{\"code\":%d,\"result\":\"", code);

#define PUT(lit)                                                        \
  do {                                                                  \
    size_t _n = strlen (lit);                                           \
    if (len + _n + 1 > cap) {                                           \
      size_t nc = (cap + _n + 1) * 2; char *t = realloc (out, nc);      \
      if (!t) { free (out); return NULL; } out = t; cap = nc; }         \
    memcpy (out + len, lit, _n); len += _n; out[len] = '\0';           \
  } while (0)

  PUT (head);
  if (result != NULL
      && append_escaped (&out, &cap, &len, result) != 0)
    { free (out); return NULL; }
  PUT ("\"}");
#undef PUT
  return out;
}

/* --- JSON decoding ------------------------------------------------------ */

/* Find the value string of "key" in a flat JSON object and unescape it
   into BUF (size BUFSZ).  Returns 0 / -1.  */
static int
extract_string (const char *json, const char *key, char *buf, size_t bufsz)
{
  char pat[64];
  snprintf (pat, sizeof pat, "\"%s\"", key);
  const char *p = strstr (json, pat);
  if (p == NULL)
    return -1;
  p += strlen (pat);
  while (*p == ' ' || *p == ':' || *p == '\t')
    ++p;
  if (*p != '"')
    return -1;
  ++p;

  size_t o = 0;
  while (*p != '\0' && *p != '"')
    {
      char c = *p;
      if (c == '\\')
        {
          ++p;
          switch (*p)
            {
            case 'n': c = '\n'; break;
            case 't': c = '\t'; break;
            case 'r': c = '\r'; break;
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            case '"': c = '"';  break;
            case '\\': c = '\\'; break;
            case '/': c = '/';  break;
            case 'u':
              {
                unsigned int v = 0;
                for (int i = 0; i < 4 && p[1]; ++i)
                  {
                    ++p;
                    v <<= 4;
                    if (*p >= '0' && *p <= '9') v |= (unsigned) (*p - '0');
                    else if (*p >= 'a' && *p <= 'f') v |= (unsigned) (*p - 'a' + 10);
                    else if (*p >= 'A' && *p <= 'F') v |= (unsigned) (*p - 'A' + 10);
                  }
                c = (char) (v & 0xff);
                break;
              }
            default: c = *p; break;
            }
        }
      if (o + 1 >= bufsz)
        return -1;
      buf[o++] = c;
      ++p;
    }
  if (*p != '"')
    return -1;
  buf[o] = '\0';
  return 0;
}

static int
extract_int (const char *json, const char *key, int *out)
{
  char pat[64];
  snprintf (pat, sizeof pat, "\"%s\"", key);
  const char *p = strstr (json, pat);
  if (p == NULL)
    return -1;
  p += strlen (pat);
  while (*p == ' ' || *p == ':' || *p == '\t')
    ++p;
  *out = (int) strtol (p, NULL, 10);
  return 0;
}

int
myrpc_decode_request (const char *json, struct myrpc_request *req)
{
  if (extract_string (json, "login", req->login, sizeof req->login) != 0)
    return -1;
  if (extract_string (json, "command", req->command, sizeof req->command) != 0)
    return -1;
  return 0;
}

int
myrpc_decode_reply (const char *json, struct myrpc_reply *rep)
{
  int code;
  if (extract_int (json, "code", &code) != 0)
    return -1;
  rep->code = code;

  rep->result = malloc (MYRPC_MAX_RESULT);
  if (rep->result == NULL)
    return -1;
  if (extract_string (json, "result", rep->result, MYRPC_MAX_RESULT) != 0)
    {
      free (rep->result);
      rep->result = NULL;
      return -1;
    }
  return 0;
}

/* --- transport ---------------------------------------------------------- */

static int
write_all (int fd, const char *buf, size_t len)
{
  size_t off = 0;
  while (off < len)
    {
      ssize_t n = write (fd, buf + off, len - off);
      if (n < 0)
        {
          if (errno == EINTR)
            continue;
          return -1;
        }
      off += (size_t) n;
    }
  return 0;
}

static int
read_all (int fd, char *buf, size_t len)
{
  size_t off = 0;
  while (off < len)
    {
      ssize_t n = read (fd, buf + off, len - off);
      if (n < 0)
        {
          if (errno == EINTR)
            continue;
          return -1;
        }
      if (n == 0)
        return 1;               /* peer closed.  */
      off += (size_t) n;
    }
  return 0;
}

int
myrpc_send_msg (int fd, enum myrpc_socket_type type,
                const struct sockaddr *dst, socklen_t dstlen,
                const char *buf, size_t len)
{
  if (type == MYRPC_SOCK_STREAM)
    {
      uint32_t nlen = htonl ((uint32_t) len);
      if (write_all (fd, (const char *) &nlen, sizeof nlen) != 0)
        return -1;
      return write_all (fd, buf, len);
    }
  else
    {
      ssize_t n = sendto (fd, buf, len, 0, dst, dstlen);
      return (n == (ssize_t) len) ? 0 : -1;
    }
}

int
myrpc_recv_msg (int fd, enum myrpc_socket_type type,
                struct sockaddr *src, socklen_t *srclen,
                char **out, size_t *out_len)
{
  if (type == MYRPC_SOCK_STREAM)
    {
      uint32_t nlen;
      int r = read_all (fd, (char *) &nlen, sizeof nlen);
      if (r != 0)
        return r;
      size_t len = ntohl (nlen);
      if (len == 0 || len > MYRPC_MAX_MESSAGE)
        return -1;
      char *buf = malloc (len + 1);
      if (buf == NULL)
        return -1;
      r = read_all (fd, buf, len);
      if (r != 0)
        {
          free (buf);
          return r;
        }
      buf[len] = '\0';
      *out = buf;
      *out_len = len;
      return 0;
    }
  else
    {
      char *buf = malloc (MYRPC_MAX_MESSAGE + 1);
      if (buf == NULL)
        return -1;
      ssize_t n = recvfrom (fd, buf, MYRPC_MAX_MESSAGE, 0, src, srclen);
      if (n < 0)
        {
          free (buf);
          return -1;
        }
      buf[n] = '\0';
      *out = buf;
      *out_len = (size_t) n;
      return 0;
    }
}

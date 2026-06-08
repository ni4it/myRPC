/* proto.h - myRPC shared protocol and helpers.

   Copyright (C) 2025 myRPC project.

   This file declares the wire protocol (minimal JSON) and the socket
   helpers shared between myRPC-client and myRPC-server.  */

#ifndef MYRPC_PROTO_H
#define MYRPC_PROTO_H

#include <stddef.h>
#include <sys/socket.h>

/* Protocol limits.  */
#define MYRPC_MAX_LOGIN    256
#define MYRPC_MAX_COMMAND  8192
#define MYRPC_MAX_RESULT   (1024 * 1024)
#define MYRPC_MAX_MESSAGE  (MYRPC_MAX_RESULT + 4096)

/* Socket type as carried in the configuration / command line.  */
enum myrpc_socket_type
{
  MYRPC_SOCK_STREAM = 0,        /* SOCK_STREAM (TCP)  */
  MYRPC_SOCK_DGRAM = 1          /* SOCK_DGRAM  (UDP)  */
};

/* A decoded request coming from a client.  */
struct myrpc_request
{
  char login[MYRPC_MAX_LOGIN];
  char command[MYRPC_MAX_COMMAND];
};

/* A decoded reply coming from the server.  */
struct myrpc_reply
{
  int code;                     /* 0 success, 1 error.  */
  char *result;                 /* heap allocated, caller frees.  */
};

/* --- JSON encode / decode ----------------------------------------------- */

/* Build a request JSON object:
   {"login":"...","command":"..."}.
   Returns a newly allocated NUL terminated string or NULL on error.  */
char *myrpc_encode_request (const char *login, const char *command);

/* Build a reply JSON object:
   {"code":N,"result":"..."}.
   Returns a newly allocated NUL terminated string or NULL on error.  */
char *myrpc_encode_reply (int code, const char *result);

/* Parse a request JSON string into REQ.
   Returns 0 on success, -1 on malformed input.  */
int myrpc_decode_request (const char *json, struct myrpc_request *req);

/* Parse a reply JSON string into REP (REP->result is heap allocated).
   Returns 0 on success, -1 on malformed input.  */
int myrpc_decode_reply (const char *json, struct myrpc_reply *rep);

/* --- transport ---------------------------------------------------------- */

/* Send the whole buffer LEN bytes; returns 0 or -1.  Length-prefixed
   framing is used for stream sockets, single datagram for dgram.  */
int myrpc_send_msg (int fd, enum myrpc_socket_type type,
                    const struct sockaddr *dst, socklen_t dstlen,
                    const char *buf, size_t len);

/* Receive a whole message.  On success *out points to a heap allocated
   NUL terminated buffer (caller frees) and *out_len holds its length.
   For dgram servers the source address is stored in SRC/SRCLEN.
   Returns 0 on success, -1 on error, 1 on orderly peer shutdown.  */
int myrpc_recv_msg (int fd, enum myrpc_socket_type type,
                    struct sockaddr *src, socklen_t *srclen,
                    char **out, size_t *out_len);

#endif /* MYRPC_PROTO_H */

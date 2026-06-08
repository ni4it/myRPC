/* config.h - myRPC configuration file handling.

   Copyright (C) 2025 myRPC project.  */

#ifndef MYRPC_CONFIG_H
#define MYRPC_CONFIG_H

#include "proto.h"

struct myrpc_config
{
  int port;
  enum myrpc_socket_type socket_type;
};

/* Parse a "key = value" configuration file (lines starting with '#' or
   ';' are comments).  Recognised keys: port, socket_type.
   Returns 0 on success, -1 on error.  */
int myrpc_config_load (const char *path, struct myrpc_config *cfg);

/* Check whether LOGIN appears (one name per line) in the whitelist file
   PATH.  Returns 1 if allowed, 0 if not, -1 on file error.  */
int myrpc_user_allowed (const char *path, const char *login);

#endif /* MYRPC_CONFIG_H */

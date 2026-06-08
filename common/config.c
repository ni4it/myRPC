/* config.c - myRPC configuration file handling.

   Copyright (C) 2025 myRPC project.  */

#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Strip leading/trailing whitespace in place; returns pointer into S.  */
static char *
trim (char *s)
{
  while (*s != '\0' && isspace ((unsigned char) *s))
    ++s;
  if (*s == '\0')
    return s;
  char *end = s + strlen (s) - 1;
  while (end > s && isspace ((unsigned char) *end))
    *end-- = '\0';
  return s;
}

int
myrpc_config_load (const char *path, struct myrpc_config *cfg)
{
  FILE *fp = fopen (path, "r");
  if (fp == NULL)
    return -1;

  /* Defaults.  */
  cfg->port = 1234;
  cfg->socket_type = MYRPC_SOCK_STREAM;

  char line[512];
  while (fgets (line, sizeof line, fp) != NULL)
    {
      char *p = trim (line);
      if (*p == '\0' || *p == '#' || *p == ';')
        continue;

      char *eq = strchr (p, '=');
      if (eq == NULL)
        continue;
      *eq = '\0';
      char *key = trim (p);
      char *val = trim (eq + 1);

      if (strcmp (key, "port") == 0)
        cfg->port = (int) strtol (val, NULL, 10);
      else if (strcmp (key, "socket_type") == 0)
        {
          if (strcmp (val, "dgram") == 0)
            cfg->socket_type = MYRPC_SOCK_DGRAM;
          else
            cfg->socket_type = MYRPC_SOCK_STREAM;
        }
    }

  fclose (fp);
  return 0;
}

int
myrpc_user_allowed (const char *path, const char *login)
{
  FILE *fp = fopen (path, "r");
  if (fp == NULL)
    return -1;

  int allowed = 0;
  char line[256];
  while (fgets (line, sizeof line, fp) != NULL)
    {
      char *p = trim (line);
      if (*p == '\0' || *p == '#' || *p == ';')
        continue;
      if (strcmp (p, login) == 0)
        {
          allowed = 1;
          break;
        }
    }

  fclose (fp);
  return allowed;
}

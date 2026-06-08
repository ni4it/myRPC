/* myRPC-client.c - console utility for the myRPC mechanism.

   Copyright (C) 2025 myRPC project.

   Connects to a myRPC-server, sends the current user's name together
   with a BASH command (JSON protocol) and prints the result.  */

#include "proto.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <pwd.h>
#include <getopt.h>
#include <errno.h>
#include <syslog.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>

struct options
{
  const char *command;
  const char *host;
  int port;
  enum myrpc_socket_type socket_type;
  const char *logfile;
};

static FILE *log_fp = NULL;

static void
log_msg (const char *fmt, ...)
{
  va_list ap;
  va_start (ap, fmt);
  if (log_fp != NULL)
    {
      vfprintf (log_fp, fmt, ap);
      fputc ('\n', log_fp);
      fflush (log_fp);
    }
  else
    vsyslog (LOG_ERR, fmt, ap);
  va_end (ap);
}

static void
usage (const char *prog)
{
  printf ("Usage: %s -c \"command\" -h host -p port (-s | -d) [--log FILE]\n"
          "\n"
          "  -c, --command \"cmd\"  BASH command to execute remotely\n"
          "  -h, --host ip         server address\n"
          "  -p, --port N          server port\n"
          "  -s, --stream          use a stream (TCP) socket\n"
          "  -d, --dgram           use a datagram (UDP) socket\n"
          "      --log FILE        write errors to FILE instead of syslog\n"
          "      --help            show this help and exit\n",
          prog);
}

/* Resolve the login name of the user running this process.  */
static const char *
current_login (void)
{
  const char *env = getenv ("USER");
  if (env != NULL && *env != '\0')
    return env;
  struct passwd *pw = getpwuid (getuid ());
  if (pw != NULL)
    return pw->pw_name;
  return "unknown";
}

static int
parse_args (int argc, char **argv, struct options *opt)
{
  static const struct option longopts[] = {
    { "command", required_argument, NULL, 'c' },
    { "host",    required_argument, NULL, 'h' },
    { "port",    required_argument, NULL, 'p' },
    { "stream",  no_argument,       NULL, 's' },
    { "dgram",   no_argument,       NULL, 'd' },
    { "log",     required_argument, NULL, 'l' },
    { "help",    no_argument,       NULL, 'H' },
    { NULL, 0, NULL, 0 }
  };

  int c;
  int got_type = 0;
  while ((c = getopt_long (argc, argv, "c:h:p:sdl:H", longopts, NULL)) != -1)
    {
      switch (c)
        {
        case 'c': opt->command = optarg; break;
        case 'h': opt->host = optarg; break;
        case 'p': opt->port = (int) strtol (optarg, NULL, 10); break;
        case 's': opt->socket_type = MYRPC_SOCK_STREAM; got_type = 1; break;
        case 'd': opt->socket_type = MYRPC_SOCK_DGRAM; got_type = 1; break;
        case 'l': opt->logfile = optarg; break;
        case 'H': usage (argv[0]); exit (EXIT_SUCCESS);
        default:  usage (argv[0]); return -1;
        }
    }

  if (opt->command == NULL || opt->host == NULL
      || opt->port <= 0 || !got_type)
    {
      fprintf (stderr, "error: missing required arguments\n");
      usage (argv[0]);
      return -1;
    }
  return 0;
}

int
main (int argc, char **argv)
{
  struct options opt = { NULL, NULL, 0, MYRPC_SOCK_STREAM, NULL };

  if (parse_args (argc, argv, &opt) != 0)
    return EXIT_FAILURE;

  if (opt.logfile != NULL)
    {
      log_fp = fopen (opt.logfile, "a");
      if (log_fp == NULL)
        {
          perror ("fopen log");
          return EXIT_FAILURE;
        }
    }
  else
    openlog ("myRPC-client", LOG_PID, LOG_USER);

  const char *login = current_login ();

  /* Resolve server address.  */
  struct sockaddr_in addr;
  memset (&addr, 0, sizeof addr);
  addr.sin_family = AF_INET;
  addr.sin_port = htons ((uint16_t) opt.port);
  if (inet_pton (AF_INET, opt.host, &addr.sin_addr) != 1)
    {
      log_msg ("invalid host address: %s", opt.host);
      fprintf (stderr, "error: invalid host address: %s\n", opt.host);
      return EXIT_FAILURE;
    }

  int type = (opt.socket_type == MYRPC_SOCK_STREAM)
             ? SOCK_STREAM : SOCK_DGRAM;
  int fd = socket (AF_INET, type, 0);
  if (fd < 0)
    {
      log_msg ("socket: %s", strerror (errno));
      perror ("socket");
      return EXIT_FAILURE;
    }

  /* For stream sockets we connect; for datagram we just remember the
     destination and pass it to sendto/recvfrom.  */
  if (opt.socket_type == MYRPC_SOCK_STREAM)
    {
      if (connect (fd, (struct sockaddr *) &addr, sizeof addr) != 0)
        {
          log_msg ("connect to %s:%d: %s", opt.host, opt.port,
                   strerror (errno));
          fprintf (stderr, "error: cannot connect to %s:%d: %s\n",
                   opt.host, opt.port, strerror (errno));
          close (fd);
          return EXIT_FAILURE;
        }
    }

  char *msg = myrpc_encode_request (login, opt.command);
  if (msg == NULL)
    {
      log_msg ("out of memory encoding request");
      close (fd);
      return EXIT_FAILURE;
    }

  if (myrpc_send_msg (fd, opt.socket_type,
                      (struct sockaddr *) &addr, sizeof addr,
                      msg, strlen (msg)) != 0)
    {
      log_msg ("send: %s", strerror (errno));
      fprintf (stderr, "error: failed to send request\n");
      free (msg);
      close (fd);
      return EXIT_FAILURE;
    }
  free (msg);

  /* Receive reply.  */
  char *reply = NULL;
  size_t reply_len = 0;
  struct sockaddr_in src;
  socklen_t srclen = sizeof src;
  int r = myrpc_recv_msg (fd, opt.socket_type,
                          (struct sockaddr *) &src, &srclen,
                          &reply, &reply_len);
  if (r != 0)
    {
      log_msg ("recv: %s", r < 0 ? strerror (errno) : "connection closed");
      fprintf (stderr, "error: failed to receive reply\n");
      close (fd);
      return EXIT_FAILURE;
    }

  struct myrpc_reply rep = { 0, NULL };
  if (myrpc_decode_reply (reply, &rep) != 0)
    {
      log_msg ("malformed reply: %s", reply);
      fprintf (stderr, "error: malformed reply from server\n");
      free (reply);
      close (fd);
      return EXIT_FAILURE;
    }
  free (reply);

  if (rep.code == 0)
    fputs (rep.result, stdout);
  else
    fputs (rep.result, stderr);
  if (rep.result != NULL && (rep.result[0] == '\0'
        || rep.result[strlen (rep.result) - 1] != '\n'))
    fputc ('\n', rep.code == 0 ? stdout : stderr);

  int exit_code = rep.code;
  free (rep.result);
  close (fd);

  if (log_fp != NULL)
    fclose (log_fp);
  else
    closelog ();

  return exit_code == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

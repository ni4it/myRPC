/* myRPC-server.c - myRPC daemon.

   Copyright (C) 2025 myRPC project.

   Listens on a socket (stream or datagram, taken from the configuration
   file), authenticates the client login against a whitelist and runs the
   requested BASH command in a separate child process, capturing stdout
   and stderr into temporary files.  Handles SIGINT/SIGTERM (graceful
   shutdown), SIGHUP (reload configuration) and SIGCHLD (reap children).

   On shutdown the server first terminates all worker processes, then
   exits.  */

#include "proto.h"
#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <getopt.h>
#include <syslog.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#ifndef CONF_PATH
#define CONF_PATH   "/etc/myRPC/myRPC.conf"
#endif
#ifndef USERS_PATH
#define USERS_PATH  "/etc/myRPC/users.conf"
#endif
#define MAX_WORKERS 256

/* --- global state shared with signal handlers --------------------------- */

static volatile sig_atomic_t g_terminate = 0;
static volatile sig_atomic_t g_reload = 0;
static volatile sig_atomic_t g_reap = 0;

/* Table of live worker PIDs so we can terminate them on shutdown.  */
static pid_t g_workers[MAX_WORKERS];

static FILE *g_logfp = NULL;    /* optional log file instead of syslog.  */

/* --- logging ------------------------------------------------------------ */

static void
log_msg (int prio, const char *fmt, ...)
{
  va_list ap;
  va_start (ap, fmt);
  if (g_logfp != NULL)
    {
      vfprintf (g_logfp, fmt, ap);
      fputc ('\n', g_logfp);
      fflush (g_logfp);
    }
  else
    vsyslog (prio, fmt, ap);
  va_end (ap);
}

/* --- worker bookkeeping ------------------------------------------------- */

static void
worker_add (pid_t pid)
{
  for (int i = 0; i < MAX_WORKERS; ++i)
    if (g_workers[i] == 0)
      {
        g_workers[i] = pid;
        return;
      }
}

static void
worker_remove (pid_t pid)
{
  for (int i = 0; i < MAX_WORKERS; ++i)
    if (g_workers[i] == pid)
      {
        g_workers[i] = 0;
        return;
      }
}

/* Terminate every live worker (used during shutdown).  */
static void
workers_terminate_all (void)
{
  for (int i = 0; i < MAX_WORKERS; ++i)
    if (g_workers[i] != 0)
      {
        kill (g_workers[i], SIGTERM);
      }
  /* Reap them.  */
  for (int i = 0; i < MAX_WORKERS; ++i)
    if (g_workers[i] != 0)
      {
        int status;
        waitpid (g_workers[i], &status, 0);
        g_workers[i] = 0;
      }
}

/* --- signal handlers ---------------------------------------------------- */

static void
on_term (int sig)
{
  (void) sig;
  g_terminate = 1;
}

static void
on_hup (int sig)
{
  (void) sig;
  g_reload = 1;
}

static void
on_chld (int sig)
{
  (void) sig;
  g_reap = 1;
}

static void
install_signals (void)
{
  struct sigaction sa;
  memset (&sa, 0, sizeof sa);

  sa.sa_handler = on_term;
  sigaction (SIGINT, &sa, NULL);
  sigaction (SIGTERM, &sa, NULL);

  sa.sa_handler = on_hup;
  sigaction (SIGHUP, &sa, NULL);

  sa.sa_handler = on_chld;
  sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;
  sigaction (SIGCHLD, &sa, NULL);
}

/* --- daemonisation ------------------------------------------------------ */

static void
daemonise (void)
{
  pid_t pid = fork ();
  if (pid < 0)
    exit (EXIT_FAILURE);
  if (pid > 0)
    exit (EXIT_SUCCESS);

  if (setsid () < 0)
    exit (EXIT_FAILURE);

  signal (SIGHUP, SIG_IGN);
  pid = fork ();
  if (pid < 0)
    exit (EXIT_FAILURE);
  if (pid > 0)
    exit (EXIT_SUCCESS);

  umask (027);
  if (chdir ("/") < 0)
    exit (EXIT_FAILURE);

  int fd = open ("/dev/null", O_RDWR);
  if (fd >= 0)
    {
      dup2 (fd, STDIN_FILENO);
      dup2 (fd, STDOUT_FILENO);
      dup2 (fd, STDERR_FILENO);
      if (fd > STDERR_FILENO)
        close (fd);
    }
}

/* --- command execution -------------------------------------------------- */

/* Read the whole content of FD into a heap buffer; caller frees.  */
static char *
slurp_fd (int fd)
{
  size_t cap = 4096, len = 0;
  char *buf = malloc (cap);
  if (buf == NULL)
    return NULL;
  lseek (fd, 0, SEEK_SET);
  for (;;)
    {
      if (len + 4096 > cap)
        {
          size_t nc = cap * 2;
          char *t = realloc (buf, nc);
          if (t == NULL)
            {
              free (buf);
              return NULL;
            }
          buf = t;
          cap = nc;
        }
      ssize_t n = read (fd, buf + len, 4096);
      if (n < 0)
        {
          if (errno == EINTR)
            continue;
          free (buf);
          return NULL;
        }
      if (n == 0)
        break;
      len += (size_t) n;
    }
  buf[len] = '\0';
  return buf;
}

/* Run COMMAND through /bin/bash -c in a child process.  The stdout and
   stderr are captured into temporary files /tmp/myRPC_XXXXXX.{stdout,stderr}.
   On return *code holds 0/1 and *result points to a heap buffer with the
   captured output (caller frees).  Returns 0 on success, -1 internal.  */
static int
run_command (const char *command, int *code, char **result)
{
  char out_tmpl[] = "/tmp/myRPC_XXXXXX";
  char err_tmpl[] = "/tmp/myRPC_XXXXXX";

  int out_fd = mkstemp (out_tmpl);
  if (out_fd < 0)
    return -1;
  int err_fd = mkstemp (err_tmpl);
  if (err_fd < 0)
    {
      close (out_fd);
      unlink (out_tmpl);
      return -1;
    }

  pid_t pid = fork ();
  if (pid < 0)
    {
      close (out_fd);
      close (err_fd);
      unlink (out_tmpl);
      unlink (err_tmpl);
      return -1;
    }

  if (pid == 0)
    {
      /* Child: redirect and exec bash.  */
      dup2 (out_fd, STDOUT_FILENO);
      dup2 (err_fd, STDERR_FILENO);
      close (out_fd);
      close (err_fd);
      execl ("/bin/bash", "bash", "-c", command, (char *) NULL);
      _exit (127);
    }

  /* Parent: track and wait for this specific worker.  */
  worker_add (pid);
  int status;
  while (waitpid (pid, &status, 0) < 0 && errno == EINTR)
    ;
  worker_remove (pid);

  int exited_ok = WIFEXITED (status) && WEXITSTATUS (status) == 0;
  *code = exited_ok ? 0 : 1;

  char *out = slurp_fd (out_fd);
  char *err = slurp_fd (err_fd);

  close (out_fd);
  close (err_fd);
  unlink (out_tmpl);
  unlink (err_tmpl);

  if (exited_ok)
    {
      free (err);
      *result = (out != NULL) ? out : strdup ("");
    }
  else
    {
      free (out);
      if (err != NULL && err[0] != '\0')
        *result = err;
      else
        {
          free (err);
          *result = strdup ("command failed");
        }
    }
  return 0;
}

/* --- request handling --------------------------------------------------- */

/* Process one decoded request and produce a reply message (heap).  */
static char *
handle_request (const char *raw)
{
  struct myrpc_request req;
  if (myrpc_decode_request (raw, &req) != 0)
    {
      log_msg (LOG_WARNING, "malformed request: %s", raw);
      return myrpc_encode_reply (1, "malformed request");
    }

  int allowed = myrpc_user_allowed (USERS_PATH, req.login);
  if (allowed < 0)
    {
      log_msg (LOG_ERR, "cannot read %s: %s", USERS_PATH, strerror (errno));
      return myrpc_encode_reply (1, "server configuration error");
    }
  if (allowed == 0)
    {
      log_msg (LOG_WARNING, "denied user '%s' command '%s'",
               req.login, req.command);
      return myrpc_encode_reply (1, "permission denied: user not allowed");
    }

  log_msg (LOG_INFO, "user '%s' command '%s'", req.login, req.command);

  int code = 1;
  char *result = NULL;
  if (run_command (req.command, &code, &result) != 0)
    return myrpc_encode_reply (1, "internal error executing command");

  char *reply = myrpc_encode_reply (code, result);
  free (result);
  return reply;
}

/* --- pending signal processing in main loop ----------------------------- */

static void
process_signals (const char *conf_path, struct myrpc_config *cfg)
{
  if (g_reap)
    {
      g_reap = 0;
      pid_t pid;
      int status;
      while ((pid = waitpid (-1, &status, WNOHANG)) > 0)
        {
          worker_remove (pid);
          log_msg (LOG_DEBUG, "reaped worker pid %d", (int) pid);
        }
    }
  if (g_reload)
    {
      g_reload = 0;
      struct myrpc_config nc;
      if (myrpc_config_load (conf_path, &nc) == 0)
        {
          log_msg (LOG_NOTICE, "SIGHUP: configuration reloaded "
                   "(port=%d, socket_type=%s)",
                   nc.port,
                   nc.socket_type == MYRPC_SOCK_STREAM ? "stream" : "dgram");
          *cfg = nc;
        }
      else
        log_msg (LOG_ERR, "SIGHUP: failed to reload configuration");
    }
}

/* --- socket setup ------------------------------------------------------- */

static int
make_listen_socket (const struct myrpc_config *cfg)
{
  int type = (cfg->socket_type == MYRPC_SOCK_STREAM)
             ? SOCK_STREAM : SOCK_DGRAM;
  int fd = socket (AF_INET, type, 0);
  if (fd < 0)
    return -1;

  int one = 1;
  setsockopt (fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);

  struct sockaddr_in addr;
  memset (&addr, 0, sizeof addr);
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl (INADDR_ANY);
  addr.sin_port = htons ((uint16_t) cfg->port);

  if (bind (fd, (struct sockaddr *) &addr, sizeof addr) != 0)
    {
      close (fd);
      return -1;
    }
  if (cfg->socket_type == MYRPC_SOCK_STREAM && listen (fd, 16) != 0)
    {
      close (fd);
      return -1;
    }
  return fd;
}

/* --- usage -------------------------------------------------------------- */

static void
usage (const char *prog)
{
  printf ("Usage: %s [options]\n"
          "\n"
          "  -f, --foreground   run in foreground (do not daemonise)\n"
          "  -c, --config PATH  configuration file (default %s)\n"
          "      --log FILE     log to FILE instead of syslog\n"
          "      --help         show this help and exit\n",
          prog, CONF_PATH);
}

int
main (int argc, char **argv)
{
  int foreground = 0;
  const char *conf_path = CONF_PATH;
  const char *logfile = NULL;

  static const struct option longopts[] = {
    { "foreground", no_argument,       NULL, 'f' },
    { "config",     required_argument, NULL, 'c' },
    { "log",        required_argument, NULL, 'l' },
    { "help",       no_argument,       NULL, 'H' },
    { NULL, 0, NULL, 0 }
  };

  int c;
  while ((c = getopt_long (argc, argv, "fc:l:H", longopts, NULL)) != -1)
    {
      switch (c)
        {
        case 'f': foreground = 1; break;
        case 'c': conf_path = optarg; break;
        case 'l': logfile = optarg; break;
        case 'H': usage (argv[0]); return EXIT_SUCCESS;
        default:  usage (argv[0]); return EXIT_FAILURE;
        }
    }

  struct myrpc_config cfg;
  if (myrpc_config_load (conf_path, &cfg) != 0)
    {
      fprintf (stderr, "error: cannot read config %s: %s\n",
               conf_path, strerror (errno));
      return EXIT_FAILURE;
    }

  if (!foreground)
    daemonise ();

  if (logfile != NULL)
    {
      g_logfp = fopen (logfile, "a");
      if (g_logfp == NULL && foreground)
        perror ("fopen log");
    }
  if (g_logfp == NULL)
    openlog ("myRPC-server", LOG_PID, LOG_DAEMON);

  install_signals ();

  log_msg (LOG_NOTICE, "myRPC-server starting (port=%d, socket_type=%s)",
           cfg.port,
           cfg.socket_type == MYRPC_SOCK_STREAM ? "stream" : "dgram");

  int listen_fd = make_listen_socket (&cfg);
  if (listen_fd < 0)
    {
      log_msg (LOG_ERR, "cannot create socket on port %d: %s",
               cfg.port, strerror (errno));
      return EXIT_FAILURE;
    }

  /* Main accept/serve loop.  */
  while (!g_terminate)
    {
      process_signals (conf_path, &cfg);

      if (cfg.socket_type == MYRPC_SOCK_STREAM)
        {
          struct sockaddr_in peer;
          socklen_t plen = sizeof peer;
          int cfd = accept (listen_fd, (struct sockaddr *) &peer, &plen);
          if (cfd < 0)
            {
              if (errno == EINTR)
                continue;
              log_msg (LOG_ERR, "accept: %s", strerror (errno));
              continue;
            }

          /* Handle each connection in a separate process.  */
          pid_t pid = fork ();
          if (pid < 0)
            {
              log_msg (LOG_ERR, "fork: %s", strerror (errno));
              close (cfd);
              continue;
            }
          if (pid == 0)
            {
              close (listen_fd);
              char *raw = NULL;
              size_t rawlen = 0;
              int r = myrpc_recv_msg (cfd, MYRPC_SOCK_STREAM,
                                      NULL, NULL, &raw, &rawlen);
              if (r == 0)
                {
                  char *reply = handle_request (raw);
                  if (reply != NULL)
                    {
                      myrpc_send_msg (cfd, MYRPC_SOCK_STREAM, NULL, 0,
                                      reply, strlen (reply));
                      free (reply);
                    }
                  free (raw);
                }
              close (cfd);
              _exit (EXIT_SUCCESS);
            }
          worker_add (pid);
          close (cfd);
        }
      else
        {
          /* Datagram: receive request, serve in a child, reply to src.  */
          struct sockaddr_in src;
          socklen_t srclen = sizeof src;
          char *raw = NULL;
          size_t rawlen = 0;
          int r = myrpc_recv_msg (listen_fd, MYRPC_SOCK_DGRAM,
                                  (struct sockaddr *) &src, &srclen,
                                  &raw, &rawlen);
          if (r != 0)
            {
              if (errno == EINTR)
                continue;
              log_msg (LOG_ERR, "recvfrom: %s", strerror (errno));
              continue;
            }

          pid_t pid = fork ();
          if (pid < 0)
            {
              log_msg (LOG_ERR, "fork: %s", strerror (errno));
              free (raw);
              continue;
            }
          if (pid == 0)
            {
              char *reply = handle_request (raw);
              if (reply != NULL)
                {
                  myrpc_send_msg (listen_fd, MYRPC_SOCK_DGRAM,
                                  (struct sockaddr *) &src, srclen,
                                  reply, strlen (reply));
                  free (reply);
                }
              free (raw);
              _exit (EXIT_SUCCESS);
            }
          worker_add (pid);
          free (raw);
        }
    }

  /* Graceful shutdown: terminate workers FIRST, then close & exit.  */
  log_msg (LOG_NOTICE, "shutting down: terminating worker processes");
  workers_terminate_all ();
  close (listen_fd);
  log_msg (LOG_NOTICE, "myRPC-server stopped");

  if (g_logfp != NULL)
    fclose (g_logfp);
  else
    closelog ();

  return EXIT_SUCCESS;
}

#include "spawn.h"
#include "array.h"
#include "assert.h"
#include "log.h"
#include "result.h"
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <wordexp.h>

typedef Buffer(char, 64 * 1024) command_t;
static command_t cmd = {0};

static result_t exec(command_t command) {
  int fds[2];

  if (pipe(fds) < 0) {
    log_error("cannot create pipe: %s", strerror(errno));
    return ERR_SPW_PIPE;
  }

  if (fcntl(fds[1], F_SETFD, FD_CLOEXEC) < 0) {
    log_error("cannot set pipe close-on-exec: %s", strerror(errno));
    return ERR_SPW_PIPE;
  }

  pid_t pid = fork();

  if (pid == 0) {
    close(fds[0]);

    log_debug("launching %s", command.buf);

    wordexp_t exp = {0};
    wordexp(command.buf, &exp, WRDE_NOCMD);
    exp.we_wordv[exp.we_wordc] = NULL;

    execvp(exp.we_wordv[0], exp.we_wordv);
    wordfree(&exp);

    int err = errno;
    ssize_t written = write(fds[1], &err, sizeof(err));
    (void)written;
    exit(127);
  }

  close(fds[1]);
  int err = 0;
  ssize_t n = read(fds[0], &err, sizeof(err));
  close(fds[0]);

  if (n > 0) {
    log_error("cannot run selected command: %s", strerror(err));
    return ERR_SPW_EXEC;
  }

  return OK;
}

static void cpyrest(size_t start, literal_t tpl, command_t *dst) {
  for (size_t i = start; i < tpl.len; i++) {
    if (tpl.buf[i] == '%' && tpl.buf[i + 1] == '%') {
      dst->buf[dst->len++] = '%';
      i++;
    } else {
      dst->buf[dst->len++] = tpl.buf[i];
    }
  }
  dst->buf[dst->len] = 0;
}

static result_t expand(literal_t tpl, literal_t args, command_t *dst) {
  log_debug("expanding %s with %s", tpl.buf, args.buf);
  memset(dst->buf, 0, dst->len);
  dst->len = 0;

  if (args.len == 0) {
    cpyrest(0, tpl, dst);
    return OK;
  }

  wordexp_t exp = {0};
  wordexp(args.buf, &exp, WRDE_NOCMD);

  uint64_t tplcur = 0;
  for (uint64_t i = 0; i < exp.we_wordc; i++) {
    if (dst->len >= sizeof(dst->buf))
      return ERR_SPW_OUT_OF_BOUND;

    char *word = exp.we_wordv[i];
    for (; tplcur < tpl.len; tplcur++) {
      if (tpl.buf[tplcur] == '%') {
        tplcur++;

        if (tpl.buf[tplcur] == 's') {
          // %s gets replaced
          uint64_t len = strlen(word);
          if (len >= UINT32_MAX)
            return ERR_SPW_OUT_OF_BOUND;

          memcpy(dst->buf + dst->len, word, len);
          dst->len += (uint32_t)len;
          tplcur++;
          break;
        } else if (tpl.buf[tplcur] == '%') {
          // %% escaped from %
          dst->buf[dst->len++] = '%';
          continue;
        }
      }

      dst->buf[dst->len] = tpl.buf[tplcur];
      dst->len++;
    }
  }

  if (tplcur < tpl.len)
    cpyrest(tplcur, tpl, dst);

  dst->buf[dst->len] = 0;
  wordfree(&exp);
  return OK;
}

result_t spw_launch(literal_t tpl, literal_t args) {
  expand(tpl, args, &cmd);
  return exec(cmd);
}

result_t spw_termlaunch(literal_t tpl, literal_t args) {
  command_t term = {0};
  ssize_t termlen = 0;
  result_t result = OK;

  expand(tpl, args, &cmd);

  termlen = snprintf(term.buf, sizeof(term.buf),
                     "x-terminal-emulator -H -e \"%s\"", cmd.buf);
  if (termlen <= 0)
    return ERR_SPW_EXEC;
  term.len = (uint32_t)termlen;

  result = exec(term);

  if (result == OK)
    return OK;

  termlen = snprintf(term.buf, sizeof(term.buf),
                     "xdg-terminal-exec --hold \"%s\"", cmd.buf);
  if (termlen <= 0)
    return ERR_SPW_EXEC;
  term.len = (uint32_t)termlen;

  return exec(term);
}

#ifdef TEST
#include "../test/test.h"

void test_expand(void) {
  literal_t tpl = {.buf = "hello %s", .len = 8};
  literal_t args = {.buf = "world", .len = 5};
  command_t cmd = {0};

  expand(tpl, args, &cmd);
  expectEqls(cmd.buf, "hello world", 12, "templates a single value (end)");

  tpl.buf = "%s hello %s";
  tpl.len = 11;
  args.buf = "world lol";
  args.len = 9;
  expand(tpl, args, &cmd);
  expectEqls(cmd.buf, "world hello lol", 16,
             "templates multiple values (start and end)");

  tpl.buf = "%%s hello %s";
  tpl.len = 12;
  args.buf = "world";
  args.len = 9;
  expand(tpl, args, &cmd);
  expectEqls(cmd.buf, "%s hello world", 15, "escapes %");

  tpl.buf = "hello %s";
  tpl.len = 8;
  args.buf = "world lol";
  args.len = 9;
  expand(tpl, args, &cmd);
  expectEqls(cmd.buf, "hello world", 12, "handles too many arguments");

  tpl.buf = "%s hello %s";
  tpl.len = 11;
  args.buf = "world";
  args.len = 5;
  expand(tpl, args, &cmd);
  expectEqls(cmd.buf, "world hello %s", 15, "handles too little arguments");

  tpl.buf = "%%s hello";
  tpl.len = 9;
  args.buf = "";
  args.len = 0;
  expand(tpl, args, &cmd);
  expectEqls(cmd.buf, "%s hello", 9, "escapes % without arguments");

  tpl.buf = "hello";
  tpl.len = 5;
  args.buf = "";
  args.len = 0;
  expand(tpl, args, &cmd);
  expectEqls(cmd.buf, "hello", 6, "handles no arguments");
}

int main(void) {
  log_init(LOG_LEVEL_DEBUG);

  suite(test_expand);

  return report();
}
#endif

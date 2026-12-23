#include "parser.h"
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static Buffer(literal_t, 10) argv = {0};
static void make_argv(literal_t args) {
  bool quoting = false;
  const char *last_buf = args.buf;
  for (size_t i = 0; i < args.len; i++) {
    if (args.buf[i] == '"') {
      if (quoting) {
        argv.buf[argv.len].len = (size_t)(&args.buf[i] - last_buf);
        argv.len++;
        quoting = false;
      } else {
        quoting = true;
        last_buf = argv.buf[argv.len].buf = &args.buf[i + 1];
      }
      continue;
    }

    if (args.buf[i] == ' ' || args.buf[i] == 0) {
      // skip if within quotes or if between quotes
      if (quoting || !argv.buf[argv.len].buf)
        continue;

      argv.buf[argv.len].len = (size_t)(&args.buf[i] - last_buf);
      argv.len++;
      continue;
    }

    if (quoting || argv.buf[argv.len].buf)
      continue;

    last_buf = argv.buf[argv.len].buf = &args.buf[i];
  }
}

void cmd_template(literal_t tpl, literal_t args) {
  make_argv(args);
}

#ifdef TEST
#include "../test/test.h"

void arg_parser(void) {
  test("unquoted");
  literal_t subject = {
      .buf = "one two three",
      .len = 14,
  };
  make_argv(subject);

  expectEqls(argv.buf[0].buf, "one", argv.buf[0].len, "first arg");
  expectEqllu(argv.buf[0].len, 3, "first arg len");
  expectEqls(argv.buf[1].buf, "two", argv.buf[1].len, "second arg");
  expectEqllu(argv.buf[1].len, 3, "second arg len");
  expectEqls(argv.buf[2].buf, "three", argv.buf[2].len, "third arg");
  expectEqllu(argv.buf[2].len, 5, "third arg len");

  memset(&argv, 0, sizeof(argv));

  test("empty");
  subject.buf = NULL;
  subject.len = 0;
  make_argv(subject);

  expectEqllu(argv.len, 0, "stays empty");
  
  memset(&argv, 0, sizeof(argv));

  test("quoted");
  subject.buf = "\"one\" \"two lol\"";
  subject.len = 16;
  make_argv(subject);

  expectEqllu(argv.len, 2, "parses two args");
  expectEqls(argv.buf[0].buf, "one", argv.buf[0].len, "first arg");
  expectEqllu(argv.buf[0].len, 3, "first arg len");
  expectEqls(argv.buf[1].buf, "two lol", argv.buf[1].len, "second arg");
  expectEqllu(argv.buf[1].len, 7, "second arg len");

  memset(&argv, 0, sizeof(argv));
  test("mixed");
  subject.buf = "one \"two lol\" three";
  subject.len = 20;
  make_argv(subject);
  
  expectEqllu(argv.len, 3, "parses three args");
  expectEqls(argv.buf[0].buf, "one", argv.buf[0].len, "first arg");
  expectEqllu(argv.buf[0].len, 3, "first arg len");
  expectEqls(argv.buf[1].buf, "two lol", argv.buf[1].len, "second arg");
  expectEqllu(argv.buf[1].len, 7, "second arg len");
  expectEqls(argv.buf[2].buf, "three", argv.buf[2].len, "third arg");
  expectEqllu(argv.buf[2].len, 5, "third arg len");
}

int main(void) {
  suite(arg_parser);
  return report();
}
#endif

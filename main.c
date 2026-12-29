#include "src/array.h"
#include "src/bang.h"
#include "src/cli.h"
#include "src/color.h"
#include "src/config.h"
#include "src/ctx.h"
#include "src/fuzzy.h"
#include "src/log.h"
#include "src/result.h"
#include "src/run.h"
#include "src/shell.h"
#include "src/spawn.h"
#include "src/ui.h"
#include "src/utils.h"
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct {
  ui_font_t *text;
  ui_font_t *status;
} fonts = {0};

static struct {
  strings_t bins;
  literals_t bang;
  strings_t preview;
} lists = {0};

static config_t config = {0};
static indices_t results = {0};

static Buffer(char, 1024) term = {0};
static uint32_t selected_idx = 0;
static uint32_t offset = 0;
static uint32_t cursor = 0;
static uint32_t selected_bang_idx = 0;

enum { MAX_FILTERED = 5 };

// state machine
//   BIN_SEARCH  -> [when ! is first char] -> BANG_SEARCH
//   BANG_SEARCH -> [on enter] -> BANG_INPUT
//                  [when ! is not first char] -> BIN_SEARCH
//   BANG_INPUT  -> [on escape) BIN_SEARCH
typedef enum {
  MODE_BIN_SEARCH,
  MODE_BANG_SEARCH,
  MODE_BANG_INPUT,
} ui_mode_t;
static ui_mode_t mode = MODE_BIN_SEARCH;

static uint32_t utf8_cursor_retreat(const char *s, uint32_t i) {
  if (i == 0)
    return 0;

  i--;
  while (i > 0 && ((unsigned char)s[i] & 0xc0) == 0x80)
    i--;
  return i;
}

static uint32_t utf8_cursor_advance(const char *s, uint32_t len, uint32_t i) {
  if (i >= len)
    return len;

  i++;
  while (i < len && ((unsigned char)s[i] & 0xc0) == 0x80)
    i++;
  return i;
}

void handle_term_change(void) {
  if (term.len == 0 || lists.bang.len == 0) {
    mode = MODE_BIN_SEARCH;
  } else if (mode == MODE_BIN_SEARCH) {
    if (term.buf[0] == '!') {
      mode = MODE_BANG_SEARCH;
    }
  } else if (mode == MODE_BANG_SEARCH) {
    if (term.buf[0] != '!') {
      mode = MODE_BIN_SEARCH;
    }
  }

  if (mode == MODE_BANG_SEARCH) {
    fuz_find(ToSliceN(literal_t, term, 1), &lists.bang, &results);
  } else if (mode == MODE_BIN_SEARCH) {
    literals_t bins = {lists.bins.buf, lists.bins.len};
    fuz_find(ToSlice(literal_t, term), &bins, &results);
  }
}

bool handle_key(shl_kbd_event_t evt, shl_key_t key, char *buf, uint32_t len) {
  if (evt == SHL_KBD_EVENT_KEYDOWN) {
    switch (key) {
    case SHL_KEY_BUFFER: {
      if (len > ArraySize(term.buf) - 1 - term.len)
        break;

      memmove(term.buf + cursor + len, term.buf + cursor, term.len - cursor);
      memcpy(term.buf + cursor, buf, len);
      term.len += len;
      term.buf[term.len] = 0;
      cursor += len;

      handle_term_change();
      selected_idx = 0;
      offset = 0;
      break;
    }
    case SHL_KEY_BACKSPACE: {
      if (!cursor)
        break;

      uint32_t prev = utf8_cursor_retreat(term.buf, cursor);
      memmove(term.buf + prev, term.buf + cursor, term.len - cursor);
      term.len -= cursor - prev;
      term.buf[term.len] = 0;
      cursor = prev;

      handle_term_change();
      selected_idx = 0;
      offset = 0;
      break;
    }
    case SHL_KEY_DELETE: {
      if (cursor == term.len)
        break;

      uint32_t next = utf8_cursor_advance(term.buf, term.len, cursor);
      memmove(term.buf + cursor, term.buf + next, term.len - cursor);
      term.len -= next - cursor;
      term.buf[term.len] = 0;

      handle_term_change();
      selected_idx = 0;
      offset = 0;
      break;
    }
    case SHL_KEY_DOWN:
      if (!results.len)
        break;
      selected_idx += selected_idx < results.len - 1;
      offset += selected_idx != results.len - 1 &&
                selected_idx - offset == MAX_FILTERED - 1;
      break;
    case SHL_KEY_UP:
      selected_idx -= selected_idx > 0;
      offset -= offset > 0 && selected_idx - offset == 0;
      break;
    case SHL_KEY_LEFT:
      cursor = utf8_cursor_retreat(term.buf, cursor);
      break;
    case SHL_KEY_RIGHT:
      cursor = utf8_cursor_advance(term.buf, term.len, cursor);
      break;
    case SHL_KEY_CANCEL:
      exit(0);
    case SHL_KEY_CONFIRM: {
      if (!results.len)
        break;

      if (mode == MODE_BANG_SEARCH) {
        selected_bang_idx = results.buf[selected_idx];
        mode = MODE_BANG_INPUT;
        term.len = 0;
        cursor = 0;
        break;
      }

      literal_t tpl = {0};
      literal_t args = {0};
      if (mode == MODE_BIN_SEARCH) {
        tpl.buf = lists.bins.buf[results.buf[selected_idx]].buf;
        tpl.len = lists.bins.buf[results.buf[selected_idx]].len;
      } else {
        tpl.buf = config.bangs.vals[selected_bang_idx].buf;
        tpl.len = config.bangs.vals[selected_bang_idx].len;
        args.buf = term.buf;
        args.len = term.len;
      }

      log_debug("tpl: %s", tpl.buf);
      log_debug("args: %s", args.buf);

      int status = spw_launch(tpl, args) == OK ? 0 : 1;
      exit(status);
    }
    case SHL_KEY_CONFIRM_SPECIAL: {
      if (!results.len)
        break;

      literal_t tpl = {0};
      literal_t args = {0};
      if (mode == MODE_BIN_SEARCH) {
        tpl.buf = lists.bins.buf[results.buf[selected_idx]].buf;
        tpl.len = lists.bins.buf[results.buf[selected_idx]].len;
      } else {
        tpl.buf = config.bangs.vals[selected_bang_idx].buf;
        tpl.len = config.bangs.vals[selected_bang_idx].len;
        args.buf = term.buf;
        args.len = term.len;
      }

      int status = spw_termlaunch(tpl, args) == OK ? 0 : 1;
      exit(status);
    }
    case SHL_KEY_UNKNOWN:
    default:
      return false;
    }
  }

  return true;
}

static struct {
  double inputx, inputy, inputw, inputh;
  double padx;
  double chipw;
} drawctx = {0};

void draw_status(const char *line) {
  ui_txt_t opts = {
      .font = fonts.status,
      .size = config.font.size,
      .align = UI_TXT_ALIGN_CENTER,
      .color = config.color.status,
      .weight = UI_TXT_WEIGHT_BOLD,
  };
  ui_txt_bounds_t bounds = {0};

  ui_txt_init(opts, line, &bounds);
  ui_txt_commit(opts, drawctx.inputx + drawctx.inputw / 2,
                drawctx.inputy - bounds.height - (double)config.font.size / 2,
                &bounds, line);
}

void draw_li(size_t i, literal_t *ltxt, literal_t *rtxt) {
  ui_txt_t opts;
  opts.font = fonts.text;
  opts.size = config.font.size * 1.25;
  opts.align = UI_TXT_ALIGN_LEFT;
  opts.color = config.color.text;
  opts.weight = UI_TXT_WEIGHT_NORMAL;

  double liw = drawctx.inputw;
  double lih = drawctx.inputh * 0.75;
  double lix = drawctx.inputx;
  double liy = (drawctx.inputy + drawctx.inputh) + lih * (double)i;

  ui_txt_bounds_t bounds = {0};
  ui_txt_init(opts, term.buf, &bounds);

  color_t background =
      i + offset == selected_idx ? config.color.selected : config.color.bar;
  ui_rect(lix, liy, liw, lih, background);

  if (ltxt && ltxt->len) {
    double txtx = lix + drawctx.padx;
    double txty = liy + lih / 2 + (bounds.ascent - bounds.descent) / 2;
    opts.color = color_opacity(config.color.text, 0x99);
    ui_txt(opts, txtx, txty, ltxt->buf);
  }

  if (rtxt && rtxt->len) {
    opts.font = fonts.status;
    opts.size = config.font.size;
    opts.align = UI_TXT_ALIGN_RIGHT;
    opts.color = config.color.text;
    opts.weight = UI_TXT_WEIGHT_NORMAL;
    double y = liy + lih / 2 + (bounds.ascent - bounds.descent) / 2;
    ui_txt(opts, lix + liw - drawctx.padx, y, rtxt->buf);
  }
}

void draw_term(void) {
  ui_txt_bounds_t bounds = {0};
  ui_txt_t opts = {
      .align = UI_TXT_ALIGN_LEFT,
      .font = fonts.text,
      .color = config.color.text,
      .size = config.font.size * 1.25,
      .weight = UI_TXT_WEIGHT_NORMAL,
  };

  ui_txt_init(opts, "", &bounds);
  double x = drawctx.inputx + drawctx.padx + drawctx.chipw;
  double y = drawctx.inputy + drawctx.inputh / 2 +
             (bounds.ascent - bounds.descent) / 2;

  if (term.len) {
    ui_txt(opts, x, y, term.buf);
  }

  char backup = term.buf[cursor];
  term.buf[cursor] = 0;
  ui_txt_init(opts, term.buf, &bounds);

  double cursorx = x + bounds.x_advance;
  double cursorh = bounds.ascent + bounds.descent;
  double cursorw = 2;
  double cursory = y - bounds.ascent;
  ui_rect(cursorx, cursory, cursorw, cursorh, config.color.text);
  term.buf[cursor] = backup;
}

void draw_chip(void) {
  assert(mode == MODE_BANG_INPUT && "chip can only be drawn in input mode");
  const char *bang = lists.bang.buf[selected_bang_idx].buf;

  ui_txt_t opts = {
      .align = UI_TXT_ALIGN_LEFT,
      .color = config.color.text,
      .font = fonts.status,
      .size = config.font.size,
      .weight = UI_TXT_WEIGHT_BOLD,
  };

  ui_txt_bounds_t bounds;
  ui_txt_init(opts, bang, &bounds);

  drawctx.chipw = bounds.width + 2 * drawctx.padx;

  color_t bg = color_opacity(config.color.selected, 0x99);
  ui_rect(drawctx.inputx, drawctx.inputy, drawctx.chipw, drawctx.inputh, bg);

  ui_txt(opts, drawctx.inputx + drawctx.padx,
         drawctx.inputy + drawctx.inputh / 2 +
             (bounds.ascent - bounds.descent) / 2,
         bang);
}

void handle_draw(uint32_t w, uint32_t h, ctx_t **ctx) {
  if (ctx_get(w, h, ctx) != OK)
    return;

  ui_start_frame(*ctx, config.color.overlay);

  drawctx.inputw = config.font.size * 40;
  drawctx.inputh = config.font.size * 4;
  drawctx.inputx = (double)w / 2 - drawctx.inputw / 2;
  drawctx.inputy = (double)h / 3;
  drawctx.padx = config.font.size;
  drawctx.chipw = 0;

  ui_rect(drawctx.inputx, drawctx.inputy, drawctx.inputw, drawctx.inputh,
          config.color.bar);

  switch (mode) {
  case MODE_BIN_SEARCH: {
    draw_status("ENTER Run · SHIFT+ENTER Terminal · ESC Cancel");
    for (size_t i = 0; i < min(results.len, MAX_FILTERED); i++) {
      size_t index = results.buf[i + offset];
      literal_t bin = {lists.bins.buf[index].buf, lists.bins.buf[index].len};
      draw_li(i, &bin, NULL);
    }
    break;
  }
  case MODE_BANG_SEARCH: {
    draw_status("ENTER Select · ESC Cancel");
    for (size_t i = 0; i < min(results.len, MAX_FILTERED); i++) {
      size_t index = results.buf[i + offset];
      literal_t bang = {lists.bang.buf[index].buf, lists.bang.buf[index].len};
      literal_t preview = {lists.preview.buf[index].buf,
                           lists.preview.buf[index].len};
      draw_li(i, &bang, &preview);
    }
    break;
  }
  case MODE_BANG_INPUT: {
    draw_status("ENTER Run · SHIFT+ENTER Terminal · ESC Cancel");
    draw_chip();
    break;
  }
  default:
    assert(false && "unreacheable");
  }

  draw_term();
}

bool handle_pointer(shl_ptr_event_t evt, shl_ptr_btn_t btn, double x,
                    double y) {
  (void)evt;
  (void)btn;
  (void)x;
  (void)y;
  return false;
}

static shl_callbacks_t callbacks = {
    .draw = handle_draw,
    .key = handle_key,
    .pointer = handle_pointer,
};

void cleanup(void) {
  cfg_deinit(&config);
  run_deinit(&lists.bins);
  bang_deinit(&lists.preview);
  fuz_deinit(&results);
}

int main(int argc, char *const *argv) {
  cli_opts_t *cli_opts;
  cli_parse(argc, argv, &cli_opts);
  assert(cli_opts && "cli_opts must be non-null");

  log_init(cli_opts->debug ? LOG_LEVEL_DEBUG : LOG_LEVEL_INFO);
  log_debug("cli options: configuration=%s",
            cli_opts->config ? cli_opts->config : "(null)");
  log_debug("cli options: debug=%s", cli_opts->debug ? "true" : "false");

  atexit(cleanup);

  if (cli_opts->config) {
    cfg_frompath(&config, cli_opts->config);
  } else {
    char *path = cfg_path();
    cfg_frompath(&config, path);
    free(path);
  }

  if (cli_opts->debug)
    cfg_debug(&config);

  if (ui_init() != OK)
    return 1;

  shl_shell_t *shl = NULL;
  if (shl_create(callbacks, &shl) != OK)
    return 1;
  assert(shl && "shl must be non-null");

  ui_font_family(config.font.text.buf, &fonts.text);
  ui_font_family(config.font.status.buf, &fonts.status);

  run_init(&lists.bins);
  bang_init(&lists.bang, &lists.preview, &config);

  // Prime the list
  handle_term_change();

  return shl_run() == OK ? 0 : 1;
}

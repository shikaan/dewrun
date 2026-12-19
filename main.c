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
  literals_t *bin;
  literals_t *bang;
  literals_t *preview;
} lists = {0};

static indices_t *results = NULL;
static Buffer(char, 1024) term = {0};
static size_t selected_idx = 0;
static size_t offset = 0;
static config_t *config = NULL;
static size_t cursor = 0;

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

static inline bool isbang(void) { return (term.len > 0 && term.buf[0] == '!'); }

static size_t utf8_cursor_retreat(const char *s, size_t i) {
  if (i == 0)
    return 0;

  i--;
  while (i > 0 && ((unsigned char)s[i] & 0xc0) == 0x80)
    i--;
  return i;
}

static size_t utf8_cursor_advance(const char *s, size_t len, size_t i) {
  if (i >= len)
    return len;

  i++;
  while (i < len && ((unsigned char)s[i] & 0xc0) == 0x80)
    i++;
  return i;
}

void handle_term_change(void) {
  if (term.len == 0 || IsEmpty(lists.bang)) {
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
    fuz_find(ToSliceN(literal_t, term, 1), lists.bang, &results);
  } else if (mode == MODE_BIN_SEARCH) {
    fuz_find(ToSlice(literal_t, term), lists.bin, &results);
  }
}

bool handle_key(shl_kbd_event_t evt, shl_key_t key, char *buf, size_t len) {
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

      size_t prev = utf8_cursor_retreat(term.buf, cursor);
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

      size_t next = utf8_cursor_advance(term.buf, term.len, cursor);
      memmove(term.buf + cursor, term.buf + next, term.len - cursor);
      term.len -= next - cursor;
      term.buf[term.len] = 0;

      handle_term_change();
      selected_idx = 0;
      offset = 0;
      break;
    }
    case SHL_KEY_DOWN:
      if (!results->len)
        break;
      selected_idx += selected_idx < results->len - 1;
      offset += selected_idx != results->len - 1 &&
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
      if (results->len == 0)
        break;
      const char *command = lists.bin->buf[results->buf[selected_idx]].buf;
      if (spw_launch(command) == OK) {
        exit(0);
      }
      // TODO: error handling
      break;
    }
    case SHL_KEY_CONFIRM_SPECIAL: {
      if (results->len == 0)
        break;
      const char *command = lists.bin->buf[results->buf[selected_idx]].buf;
      if (spw_launch_term(command) == OK) {
        exit(0);
      }
      // TODO: error handling
      break;
    }
    case SHL_KEY_UNKNOWN:
    default:
      return false;
    }
  }

  return true;
}

void handle_draw(uint32_t w, uint32_t h, ctx_t **ctx) {
  if (ctx_get(w, h, ctx) != OK)
    return;

  ui_start_frame(*ctx, config->color.overlay);

  double inputw = config->font.size * 40;
  double inputh = config->font.size * 4;
  double inputx = (double)w / 2 - inputw / 2;
  double inputy = (double)h / 3;

  ui_txt_bounds_t bounds;
  ui_txt_bounds_t prevbounds;

  const char *status = "ENTER Run · SHIFT+ENTER Terminal · ESC Cancel";
  ui_txt_t statusopts = {
      .font = fonts.status,
      .size = config->font.size,
      .align = UI_TXT_ALIGN_CENTER,
      .color = config->color.status,
      .weight = UI_TXT_WEIGHT_BOLD,
  };

  ui_txt_init(statusopts, status, &bounds);
  ui_txt_commit(statusopts, inputx + inputw / 2,
                inputy - bounds.height - (double)config->font.size / 2, &bounds,
                status);

  ui_rect(inputx, inputy, inputw, inputh, config->color.bar);

  ui_txt_t restxtopts = {
      .font = fonts.text,
      .size = config->font.size * 1.25,
      .align = UI_TXT_ALIGN_LEFT,
      .color = config->color.text,
      .weight = UI_TXT_WEIGHT_NORMAL,
  };

  ui_txt_t prevtxtopts = {
      .font = fonts.status,
      .size = config->font.size,
      .align = UI_TXT_ALIGN_RIGHT,
      .color = config->color.text,
      .weight = UI_TXT_WEIGHT_NORMAL,
  };

  ui_txt_init(restxtopts, term.buf, &bounds);
  ui_txt_init(prevtxtopts, term.buf, &prevbounds);

  double resultw = inputw;
  double resulth = inputh * 0.75;
  double resultx = inputx;
  double resultybase = inputy + inputh;
  double padx = config->font.size;
  double restxtx = resultx + padx;

  switch (mode) {
  case MODE_BIN_SEARCH: {
    if (results) {
      for (size_t i = 0; i <  min(results->len, MAX_FILTERED); i++) {
        double resulty = resultybase + resulth * (double)i;
        double restxty =
            resulty + resulth / 2 + (bounds.ascent - bounds.descent) / 2;

        color_t background = i + offset == selected_idx ? config->color.selected
                                                        : config->color.bar;
        ui_rect(inputx, resulty, resultw, resulth, background);
        restxtopts.color = color_opacity(config->color.text, 0x99);
        size_t index = results->buf[i + offset];
        literal_t item = lists.bin->buf[index];
        ui_txt(restxtopts, restxtx, restxty, item.buf);
      }
    }
    break;
  }
  case MODE_BANG_SEARCH: {
    if (results) {
      for (size_t i = 0; i < min(results->len, MAX_FILTERED); i++) {
        double resulty = resultybase + resulth * (double)i;
        double restxty =
            resulty + resulth / 2 + (bounds.ascent - bounds.descent) / 2;

        color_t background = i + offset == selected_idx ? config->color.selected
                                                        : config->color.bar;
        ui_rect(inputx, resulty, resultw, resulth, background);
        restxtopts.color = color_opacity(config->color.text, 0x99);
        size_t index = results->buf[i + offset];
        literal_t item = lists.bang->buf[index];
        ui_txt(restxtopts, restxtx, restxty, item.buf);
        double prevtxty = resulty + resulth / 2 +
                          (prevbounds.ascent - prevbounds.descent) / 2;
        ui_txt(prevtxtopts, inputx + inputw - padx, prevtxty,
               lists.preview->buf[index].buf);
      }
    }
    break;
  }
  case MODE_BANG_INPUT:
  default: {
    // noop
  }
  }

  restxtopts.align = UI_TXT_ALIGN_LEFT;
  restxtopts.font = fonts.text;
  restxtopts.color = config->color.text;
  ui_txt_init(restxtopts, term.buf, &bounds);
  double txtx = inputx + config->font.size;
  double txty = inputy + inputh / 2 + (bounds.ascent - bounds.descent) / 2;
  if (term.len) {
    ui_txt_commit(restxtopts, txtx, txty, &bounds, term.buf);
  }

  char backup = term.buf[cursor];
  term.buf[cursor] = 0;
  ui_txt_init(restxtopts, term.buf, &bounds);
  double cursorx = txtx + bounds.x_advance;
  double cursorh = bounds.ascent + bounds.descent;
  double cursorw = 2;
  double cursory = txty - bounds.ascent;
  ui_rect(cursorx, cursory, cursorw, cursorh, config->color.text);
  term.buf[cursor] = backup;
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

int main(int argc, char *const *argv) {
  cli_opts_t *cli_opts;
  cli_parse(argc, argv, &cli_opts);
  assert(cli_opts && "cli_opts must be non-null");

  log_init(cli_opts->debug ? LOG_LEVEL_DEBUG : LOG_LEVEL_INFO);
  log_debug("cli options: configuration=%s",
            cli_opts->config ? cli_opts->config : "(null)");
  log_debug("cli options: debug=%s", cli_opts->debug ? "true" : "false");

  const char *config_path = cli_opts->config ? cli_opts->config : cfg_path();
  cfg_read(config_path, &config);
  assert(config && "config must be non-null");

  if (cli_opts->debug) {
    cfg_debug();
  }

  if (ui_init() != OK)
    return 1;

  shl_shell_t *shl = NULL;
  if (shl_create(callbacks, &shl) != OK)
    return 1;
  assert(shl && "shl must be non-null");

  ui_font_family(config->font.text, &fonts.text);
  ui_font_family(config->font.status, &fonts.status);

  run_init(&lists.bin);
  bang_init(config, &lists.bang, &lists.preview);

  // Prime the list
  handle_term_change();

  return shl_run() == OK ? 0 : 1;
}

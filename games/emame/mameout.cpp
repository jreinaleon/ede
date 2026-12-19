#include <string.h>
#include <signal.h>
#include "output_win.h"

#include "mameout.h"

mstr msg_buffer;
Fl_Text_Buffer text_buffer;

int mameout = 0;
const char *ttydev = "";

static int
get_sub_string (mstr &sub, mstr &str)
{
  const char *st = str.cstr(), *ptr;

  ptr = st + strcspn (st, "\r\n");
  if (*ptr == 0)
    return 0;

  sub = mstr(st, ptr - st);
  sub.append("\n");

  int offset = ptr - st + 1;
  char ch = *(st + offset);
  while (ch == '\n' || ch == '\r' || ch == 0)
    {
      offset ++;
      ch = *(st + offset);
    }

  str = str.get_substr(offset);

  return 1;
}

void
msg_buffer_elab ()
{
  mstr linea;
  while (get_sub_string (linea, msg_buffer))
    {
      text_buffer.append(linea.cstr());
    }
}

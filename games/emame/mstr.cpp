#include <string.h>
#include "mstr.h"

const mstr * mstr::null = new mstr;

void
mstr::init (size_t m)
{
  register unsigned int n;

  n = INIT_SIZE;
  while (n < m)
    n *= 2;
    
  heap = new char [n];
  alloc = n;
}

mstr::mstr (const char *str, int maxl)
{
  len = (str ? strlen (str) : 0);
  if (maxl >= 0 && (int)len > maxl)
    len = maxl;
  init (len+1);

  if (str)
    memcpy (heap, str, len);
  heap[len] = 0;
}

mstr::mstr (const mstr &s)
{
  len = s.len;
  init (len+1);
  memcpy (heap, s.heap, len+1);
}

mstr::~mstr ()
{
  delete [] heap;
}

void
mstr::check_space (mstr *s, uint ll)
{
  char *oldh;
  size_t ol = s->alloc;

  if (ol >= ll + 1)
    return;

  oldh = s->heap;
  s->init (ll+1);
  memcpy (s->heap, oldh, ol);
  delete [] oldh;
}

void
mstr::append (const char *s)
{
  uint n = strlen(s);

  mstr::check_space (this, this->len + n);
  memcpy (this->heap + len, s, n+1);
  len += n;
}

void
mstr::append (const mstr &s)
{
  uint n = s.length();

  mstr::check_space (this, this->len + n);
  memcpy (this->heap + len, s.heap, n+1);
  len += n;
}

mstr
mstr::get_substr(uint from, int n) const
{
  mstr t;
  if (from > len)
    from = len;
  if (from + n > len || n < 0)
    n = len - from;
  check_space (&t, n);
  memcpy (t.heap, this->heap + from, n);
  t.heap[n] = 0;
  t.len = n;
  return t;
}

void
mstr::clear ()
{
  len = 0;
  heap[0] = 0;
}

void
mstr::cut(const unsigned int n)
{
  if (len > n)
    {
      len = n;
      heap[n] = 0;
    }
}

mstr
mstr::operator=(const mstr &val)
{
  check_space (this, val.len);
  memcpy (heap, val.heap, val.len + 1);
  len = val.len;
  return *this;
}

mstr
mstr::operator=(const char *str)
{
  size_t slen = strlen(str);
  check_space (this, slen);
  memcpy (heap, str, slen + 1);
  len = slen;
  return *this;
}

char
mstr::operator[] (int n) const
{
  if (n < 0 || (unsigned int)n >= len)
    return 0;
  return heap[n];
}

int
mstrcmp (const mstr &v, const char *s)
{
  return strcmp (v.heap, s);
}

int
mstrcmp (const mstr &v, const mstr &s)
{
  return strcmp (v.heap, s.heap);
}


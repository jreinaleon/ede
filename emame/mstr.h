#ifndef MSTR_H /* -*- mode: C++; -*- */
#define MSTR_H

#include <string.h>
#include <sys/types.h>

class mstr {
 public:
  mstr () { init(INIT_SIZE); heap[0] = 0; len = 0; };
  mstr (const char *str, int n = -1);
  mstr (const mstr &s);
  ~mstr ();

  mstr get_substr(uint from, int n = -1) const;
  void clear();
  bool is_empty() const { return len == 0; };
  char * cstr() const { return heap; };
  uint length () const { return len; };
  void append (const char *s);
  void append (const mstr &s);
  void cut (const unsigned int n);

  mstr operator= (const mstr &val);
  mstr operator= (const char *val);
  char operator[](int n) const;

  struct alphacmp {
    bool operator()(const mstr & s1, const mstr & s2) const 
    { 
      return strcmp(s1.cstr(), s2.cstr()) < 0;
    } 
  }; 

  struct mystrcmp {
    bool operator() (const char *a, const char *b) const {
      return (strcmp (a, b) < 0);
    }
  };

  friend int mstrcmp (const mstr &v, const char *s);
  friend int mstrcmp (const mstr &v, const mstr &s);
  friend bool operator== (const mstr &a, const mstr &b) {
    return mstrcmp(a, b) == 0; };

  static const mstr *null;

 private:
  enum { INIT_SIZE = 8 };
  void init(size_t spc);
  static void check_space (mstr *s, uint ll);

  char *heap;
  uint alloc;
  uint len;
};

#endif

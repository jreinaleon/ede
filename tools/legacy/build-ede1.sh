#!/bin/sh
# Build EDE 1.2 (with eFLTK 2.0.8) on a modern Debian (13) for reference.
# Sources come from the old EDE subversion mirror (github.com/edeproject/svn).
#
# Usage: sh build-ede1.sh [--deps]
#   --deps   install the build dependencies with apt (needs sudo)
# Environment: PREFIX (default ~/ede-legacy/ede1), WORK (default ~/ede-legacy/src)
set -e

PREFIX=${PREFIX:-$HOME/ede-legacy/ede1}
WORK=${WORK:-$HOME/ede-legacy/src}
EFLTK_DIR=efltk/tags/efltk-2.0.8
EDE_DIR=ede-1.x/tags/ede-1.2

# Old C++ code: build as C++98, permissive, and keep GCC from optimising
# away the undefined behaviour the code relies on.
COMPAT="-std=gnu++98 -fpermissive -w -fno-strict-aliasing \
-fno-delete-null-pointer-checks -flifetime-dse=0 -fwrapv"
FT="-I/usr/include/freetype2"

if [ "$1" = "--deps" ]; then
	sudo apt-get install -y build-essential autoconf gettext git python3 \
		xvfb xauth libx11-dev libxext-dev libxft-dev libfontconfig-dev \
		libfreetype-dev libpng-dev libjpeg-dev zlib1g-dev
fi

mkdir -p "$WORK" "$PREFIX/bin" "$PREFIX/lib" "$PREFIX/include" "$PREFIX/share"

# 1. Fetch only the two folders we need from the svn mirror.
if [ ! -d "$WORK/svn/.git" ]; then
	git clone --filter=blob:none --no-checkout \
		https://github.com/edeproject/svn.git "$WORK/svn"
	git -C "$WORK/svn" sparse-checkout set "$EFLTK_DIR" "$EDE_DIR"
	git -C "$WORK/svn" checkout
fi

# 2. eFLTK
rm -rf "$WORK/efltk" && cp -r "$WORK/svn/$EFLTK_DIR" "$WORK/efltk"
cd "$WORK/efltk"

# libpng >= 1.5 hides png_struct/png_info: use the accessor functions.
python3 -I - src/images/Fl_Png.cpp <<'EOF'
import re, sys
p = sys.argv[1]; s = open(p).read()
s = s.replace("png_ptr->error_ptr", "png_get_error_ptr(png_ptr)")
s = s.replace("longjmp(png_ptr->jmpbuf, 0)", "png_longjmp(png_ptr, 1)")
s = s.replace("setjmp(png_ptr->jmpbuf)", "setjmp(png_jmpbuf(png_ptr))")
s = s.replace("png_ptr->io_ptr", "png_get_io_ptr(png_ptr)")
s = s.replace("info_ptr->channels == 4", "png_get_channels(png_ptr, info_ptr) == 4")
s = s.replace("info_ptr->bit_depth", "png_get_bit_depth(png_ptr, info_ptr)")
s = re.sub(r"\} else if\(info_ptr->num_palette > 0 \)\s*\{.*?\n        \}",
"""} else {
            png_colorp plte = NULL; int nplte = 0;
            if(png_get_PLTE(png_ptr, info_ptr, &plte, &nplte) && nplte > 0) {
                palette->ncolors = nplte;
                for( i=0; i<nplte; ++i ) {
                    palette->colors[i].b = plte[i].blue;
                    palette->colors[i].g = plte[i].green;
                    palette->colors[i].r = plte[i].red;
                }
            }
        }""", s, count=1, flags=re.S)
s = re.sub(r"\n\s*info_ptr->channels = wr_fmt->bytespp;", "", s)
s = re.sub(r"\n\s*info_ptr->sig_bit\.\w+ = 8;", "", s)
if re.search(r"(png_ptr|info_ptr)->", s):
    sys.exit("Fl_Png.cpp: direct libpng struct access left")
open(p, "w").write(s)
EOF

# 64-bit fix: Fl_Int_List keeps each int in a void* slot (8 bytes), but
# Fl_Group/Fl_Tile and Fl_Text_Display read the list as a plain int array.
# Group layout then gets garbage sizes and windows with resizable() draw
# nothing; the text display line table is wrong too.
python3 -I - src/core/Fl_Group.cpp src/widgets/Fl_Text_Display.cpp <<'EOF'
import re, sys
grp, txt = sys.argv[1], sys.argv[2]
s = open(grp).read()
old = "    }    \n    return (int*)m_sizes.data();\n}"
new = """        // Pack the values into a real int array at the start of the
        // buffer (callers index it as int*). Safe in place: slot i is
        // read before byte 4*i is written and 4*i < 8*j for all j > i.
        int n = m_sizes.size();
        int *packed = (int*)m_sizes.data();
        for (int i = 0; i < n; i++)
            packed[i] = m_sizes.item(i);
    }
    return (int*)m_sizes.data();
}"""
assert old in s, "Fl_Group.cpp: store_sizes not found"
s = s.replace(old, new, 1)
open(grp, "w").write(s)

s = open(txt).read()
n = len(re.findall(r"int \*lineStarts\s*= \(int\*\)mLineStarts\.data\(\);", s))
assert n == 5, "Fl_Text_Display.cpp: expected 5 lineStarts casts, got %d" % n
s = re.sub(r"int \*lineStarts\s*= \(int\*\)mLineStarts\.data\(\);",
           "Fl_Int_List_Ref lineStarts(mLineStarts);", s)
helper = """
// Index an Fl_Int_List element by element (its slots are void*-sized).
struct Fl_Int_List_Ref {
    const Fl_Int_List &list;
    Fl_Int_List_Ref(const Fl_Int_List &l) : list(l) {}
    int &operator[](int i) const { return list[i]; }
};
"""
first_fn = s.index("\nvoid Fl_Text_Display::")
s = s[:first_fn] + helper + s[first_fn:]
open(txt, "w").write(s)
EOF

# 64-bit fix: Xlib passes format-32 properties as arrays of long, not
# CARD32 (_NET_WORKAREA, _NET_WM_STRUT, _NET_DESKTOP_GEOMETRY). With CARD32
# the work area is read wrong and eiconman shrinks the desktop to nothing.
# The strut length is a number of items, not of bytes.
sed -i -e 's/CARD32 strut\[4\]/long strut[4]/' \
	-e 's/(unsigned char \*)&strut, sizeof(CARD32)\*4)/(unsigned char *)\&strut, 4)/' \
	-e 's/CARD32 \*val = (CARD32 \*)/long *val = (long *)/' src/core/Fl_WM.cpp
if grep -n 'CARD32' src/core/Fl_WM.cpp | grep -v '#include'; then exit 1; fi

autoconf
./configure --prefix="$PREFIX" --disable-mysql --disable-unixODBC \
	--disable-opengl --enable-xft
# Flags and libraries that the old configure does not find on its own.
sed -i "s|^CFLAGS\t\t= |CFLAGS\t\t= $FT -w -fno-strict-aliasing -fwrapv |" makeinclude
sed -i "s|^CXXFLAGS\t= |CXXFLAGS\t= $FT $COMPAT |" makeinclude
sed -i "s|^LDLIBS\t\t= \$(FLLIB) |LDLIBS\t\t= -Wl,-rpath,$PREFIX/lib \$(FLLIB) -lXft -lfontconfig |" makeinclude
sed -i "s|^DSOLIBS\t\t=.*|DSOLIBS\t\t= -lXft -lfontconfig -lX11 -lXext -lpng -ljpeg -lz -lm -lpthread -ldl|" makeinclude
# efluid needs an X display even to convert .fl files: use Xvfb.
xvfb-run -a ./emake
./emake install

# 3. EDE 1.2
export PATH="$PREFIX/bin:$PATH" LD_LIBRARY_PATH="$PREFIX/lib"
rm -rf "$WORK/ede-1.2" && cp -r "$WORK/svn/$EDE_DIR" "$WORK/ede-1.2"
cd "$WORK/ede-1.2"
# Same 64-bit CARD32 problem in edewm: it publishes _NET_WORKAREA and
# friends with 4-byte values and reads _NET_WM_STRUT the same way. The
# strut size check also compared an item count with a byte count.
sed -i 's/\bCARD32\b/long/g' edewm/Desktop.cpp edewm/Netwm.cpp
sed -i 's|(size / (sizeof(long)))|size|g' edewm/Netwm.cpp

# etip/locale/de.po is UTF-8 but its header still says "charset=CHARSET",
# which msgfmt rejects when the .po is newer than the shipped .mo.
sed -i 's/charset=CHARSET/charset=UTF-8/' */locale/*.po
autoconf
./configure --prefix="$PREFIX"
sed -i "s|^CXXFLAGS\t= |CXXFLAGS\t= $FT $COMPAT |" makeinclude
# Find eFLTK in $PREFIX/lib without LD_LIBRARY_PATH.
sed -i "s|^LIBS\t\t= |LIBS\t\t= -Wl,-rpath,$PREFIX/lib |" makeinclude
xvfb-run -a make
make install

echo "EDE 1.2 installed in $PREFIX (session: $PREFIX/bin/startede)"

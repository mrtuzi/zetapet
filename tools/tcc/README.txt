tcc -- Tiny C Compiler, bundled for building ZetaPet
===================================================

version : 0.9.27
source  : https://bellard.org/tcc/
license : GNU LGPL v2.1 (see COPYING.LIB in this folder)

Files
-----
tcc64.exe    x86_64 Windows host compiler, produces 64-bit exe (default)
tcc32.exe    i386 Windows host compiler, produces 32-bit exe
libtcc.dll   needed by tcc32.exe (it links against it at run time)
include/     tcc's own headers (it does not use the Visual Studio SDK)
lib/         import libraries (.def) and libtcc1-32.a / libtcc1-64.a

Usage
-----
build.bat         -> tools\tcc\tcc64.exe, 64-bit deskpet.exe
build.bat 32      -> tools\tcc\tcc32.exe, 32-bit deskpet.exe

tcc finds include/ and lib/ next to its own exe, so keep this folder intact
and keep the relative layout (do not move the .exe files out of tools\tcc).

Why bundle it
-------------
ZetaPet's point is "clone and build with nothing installed". The whole
toolchain is 1.4 MB and the upstream tcc zip is a plain extract, so it ships
with the source instead of asking the user to hunt for a compiler.

LGPL note
---------
tcc is redistributed here unmodified, as a separate executable, not linked
into ZetaPet. The correspondent source is the upstream release at the URL
above (tcc-0.9.27). ZetaPet's own code is MIT; the two are independent works.

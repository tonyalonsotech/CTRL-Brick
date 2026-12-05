# Build image for tools/build_vst3_windows.sh (LOCAL ONLY): the mingw-w64 cross compiler with static cairo, FreeType, libpng,
# pixman and zlib, so the Windows VST3 is one self-contained DLL; Wine + Xvfb to test it here.
FROM fedora:41
RUN dnf -y -q install mingw64-gcc mingw64-gcc-c++ mingw64-winpthreads-static mingw64-cairo-static mingw64-freetype-static \
      mingw64-libpng-static mingw64-pixman-static mingw64-zlib-static mingw64-bzip2-static mingw64-fontconfig-static \
      mingw64-expat-static mingw64-harfbuzz-static mingw64-pkg-config python3 wine-core xorg-x11-server-Xvfb xorg-x11-xauth \
      which findutils && dnf -q clean all

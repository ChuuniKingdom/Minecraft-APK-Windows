# Third-party notices — Minecraft PE for Windows v0.1.0-alpha1

## Runtime DLLs (MSYS2 / clang64 distribution)

The following DLLs are redistributed with the client so that it runs on a machine
without a compiler toolchain installed. They come from the MSYS2 `clang64`
distribution (packages: `mingw-w64-clang64-libcurl`, `-zlib`, `-libc++`,
`-gcc-libs`, and the `openssl`, `nghttp2`, `nghttp3`, `ngtcp2`, `psl`, `ssh2`,
`brotli`, `idn2`, `unistring`, `zstd`, `libiconv`, `gettext` runtime packages).

| DLL | License |
|---|---|
| libcurl-4.dll | curl (MIT-like) |
| libssl-4-x64.dll, libcrypto-4-x64.dll | OpenSSL 3.x (Apache-2.0) |
| libz-1.dll | zlib (zlib license) |
| libc++.dll | LLVM libc++ (Apache-2.0 WITH LLVM-exception) |
| libwinpthread-1.dll | GCC (GPL-3.0-with-GCC-exception, runtime library exception) |
| libnghttp2-14.dll, libnghttp3-9.dll, libngtcp2-16.dll, libngtcp2_crypto_ossl-0.dll | MIT / Apache-2.0 |
| libpsl-5.dll | MIT |
| libssh2-1.dll | BSD-3-Clause |
| libbrotlicommon.dll, libbrotlidec.dll, libbrotlienc.dll | MIT |
| libidn2-0.dll, libunistring-5.dll | LGPL-3.0-or-later (GNUC libidn2) |
| libiconv-2.dll | LGPL-2.1-or-later |
| libintl-8.dll | LGPL-2.1-or-later (gettext) |
| libzstd.dll | BSD-3-Clause / GPL-2.0 (dual) |

These libraries are redistributed unmodified. Their own licence texts and
copyright notices travel with the MSYS2 packages and are available from
<https://www.msys2.org/> and each upstream project.

## Game content

**No Minecraft content is included in this release.** The APK, its assets,
textures, sounds and all other game data are the property of Mojang Studios /
Microsoft. The port only executes libraries that the user supplies from their
own copy of the APK.

This project is not affiliated with or endorsed by Mojang Studios or Microsoft.
Minecraft is a trademark of Mojang Studios.

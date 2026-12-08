// Empirical probe: does CRT stat() see files under the Unicode project path
// when given UTF-8 bytes, and does the wide form work?
#include <sys/stat.h>
#include <errno.h>
#include <stdio.h>
#include <windows.h>

int main(void) {
    struct _stat64 s;
    // UTF-8 bytes for Desktop\Minecraft<fullwidth space>エミュレーター\...
    const char* utf8 =
        "C:/Users/GALLERIA_USER/Desktop/Minecraft\xe3\x80\x80\xe3\x82\xa8\xe3\x83\x9f\xe3\x83\xa5\xe3\x83\xac\xe3\x83\xbc\xe3\x82\xbf\xe3\x83\xbc/emulator-dev/build-stage4/bridge.so";
    int r = _stat64(utf8, &s);
    printf("_stat64(utf8) r=%d errno=%d mode=%o size=%lld\n", r, errno,
           r == 0 ? (unsigned)(s.st_mode & 07777) : 0u, r == 0 ? (long long)s.st_size : -1LL);

    int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, NULL, 0);
    wchar_t* w = (wchar_t*)HeapAlloc(GetProcessHeap(), 0, wlen * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w, wlen);
    struct _stat64 ws;
    int wr = _wstat64(w, &ws);
    printf("_wstat64(wide) r=%d errno=%d mode=%o size=%lld\n", wr, errno,
           wr == 0 ? (unsigned)(ws.st_mode & 07777) : 0u, wr == 0 ? (long long)ws.st_size : -1LL);
    printf("ACP=%u\n", (unsigned)GetACP());
    return 0;
}

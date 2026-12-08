// T81bd diagnostic (temporary): verify DELTA's dedupe synthesis actually
// produces stable non-zero st_dev/st_ino for two opens of the same file.
#include <stdio.h>
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#include <windows.h>

int main(int argc, char** argv) {
    const char* path = argv[1];
    for (int i = 0; i < 2; i++) {
        int fd = open(path, O_RDONLY);
        if (fd < 0) { printf("open failed\n"); return 1; }
        struct stat st;
        if (fstat(fd, &st) != 0) { printf("fstat failed\n"); return 1; }
        printf("pass%d: UCRT fstat st_dev=%llu st_ino=%llu size=%ld\n",
               i, (unsigned long long)st.st_dev, (unsigned long long)st.st_ino, (long)st.st_size);
        HANDLE h = (HANDLE)_get_osfhandle(fd);
        BY_HANDLE_FILE_INFORMATION fi;
        if (h != INVALID_HANDLE_VALUE && GetFileInformationByHandle(h, &fi)) {
            printf("  GetFileInfo ok: vol=%lu idxHigh=%lu idxLow=%lu -> synthesized st_dev=%lu st_ino=%llu\n",
                   fi.dwVolumeSerialNumber, fi.nFileIndexHigh, fi.nFileIndexLow,
                   fi.dwVolumeSerialNumber,
                   ((unsigned long long)fi.nFileIndexHigh << 32) | fi.nFileIndexLow);
        } else {
            printf("  GetFileInfo FAILED h=%p err=%lu\n", (void*)h, GetLastError());
        }
        close(fd);
    }
    printf("ino_t width = %zu bytes\n", sizeof(ino_t));
    return 0;
}

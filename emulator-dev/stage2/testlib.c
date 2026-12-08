// Real x86_64 Linux/Android-ABI ELF, built without a host libc.
// Every external call below is resolved to the Windows libc-shim at runtime.
typedef unsigned long size_t;
typedef long ssize_t;
typedef unsigned long uintptr_t;
typedef unsigned long pthread_t;

typedef struct { int data[10]; } pthread_mutex_t;
typedef struct { int data[12]; } pthread_cond_t;
typedef struct { int data[14]; } pthread_rwlock_t;
typedef int pthread_once_t;
typedef unsigned int pthread_key_t;
typedef struct { void* handle; long reserved[4]; } sem_t;
typedef struct { long sec; long nsec; } android_timespec;
typedef struct {
    unsigned long dev, ino, nlink;
    unsigned int mode, uid, gid, pad0;
    unsigned long rdev;
    long size, blksize, blocks;
    android_timespec atime, mtime, ctime;
    long reserved[3];
} android_stat;

extern void* malloc(size_t);
extern void free(void*);
extern size_t strlen(const char*);
extern int strcmp(const char*, const char*);
extern char* strcpy(char*, const char*);
extern char* strcat(char*, const char*);
extern void* memcpy(void*, const void*, size_t);
extern int pthread_create(pthread_t*, const void*, void* (*)(void*), void*);
extern int pthread_join(pthread_t, void**);
extern int pthread_mutex_init(pthread_mutex_t*, const void*);
extern int pthread_mutex_destroy(pthread_mutex_t*);
extern int pthread_mutex_lock(pthread_mutex_t*);
extern int pthread_mutex_unlock(pthread_mutex_t*);
extern int pthread_cond_init(pthread_cond_t*, const void*);
extern int pthread_cond_destroy(pthread_cond_t*);
extern int pthread_cond_wait(pthread_cond_t*, pthread_mutex_t*);
extern int pthread_cond_signal(pthread_cond_t*);
extern int pthread_rwlock_init(pthread_rwlock_t*, const void*);
extern int pthread_rwlock_destroy(pthread_rwlock_t*);
extern int pthread_rwlock_rdlock(pthread_rwlock_t*);
extern int pthread_rwlock_wrlock(pthread_rwlock_t*);
extern int pthread_rwlock_unlock(pthread_rwlock_t*);
extern int pthread_once(pthread_once_t*, void (*)(void));
extern int pthread_key_create(pthread_key_t*, void (*)(void*));
extern int pthread_key_delete(pthread_key_t);
extern int pthread_setspecific(pthread_key_t, const void*);
extern void* pthread_getspecific(pthread_key_t);
extern int clock_gettime(int, android_timespec*);
extern int nanosleep(const android_timespec*, android_timespec*);
extern int gettimeofday(void*, void*);
extern int sem_init(sem_t*, int, unsigned int);
extern int sem_destroy(sem_t*);
extern int sem_wait(sem_t*);
extern int sem_post(sem_t*);
extern long sysconf(int);
extern int open(const char*, int, ...);
extern int close(int);
extern ssize_t read(int, void*, size_t);
extern int stat(const char*, android_stat*);

int memory_probe(void) {
    char* text = (char*)malloc(64);
    if (!text) return 1;
    strcpy(text, "Android");
    strcat(text, "-Windows");
    if (strlen(text) != 15 || strcmp(text, "Android-Windows") != 0) {
        free(text);
        return 2;
    }
    char copy[16];
    memcpy(copy, text, 15);
    free(text);
    return strcmp(copy, "Android-Windows") == 0 ? 0 : 3;
}

int file_probe(const char* path, long expected_size) {
    android_stat info;
    if (stat(path, &info) != 0) return 10;
    if (info.size != expected_size || info.blksize != 4096) return 11;
    int fd = open(path, 0); // O_RDONLY
    if (fd < 0) return 12;
    char data[32];
    for (int i = 0; i < 32; ++i) data[i] = 0;
    ssize_t count = read(fd, data, 31);
    if (close(fd) != 0) return 13;
    if (count != expected_size) return 14;
    if (data[15] != 0) return 60;
    for (int i = 0; i < 15; ++i) {
        if (data[i] != "MCEngine stage2"[i]) return 40 + i;
    }
    return 0;
}

int sysconf_probe(void) {
    if (sysconf(0x27) != 4096) return 20; // _SC_PAGESIZE
    if (sysconf(0x61) < 1) return 21;    // _SC_NPROCESSORS_ONLN
    if (sysconf(0x62) < 1) return 22;    // _SC_PHYS_PAGES
    return sysconf(0x64) == 1 ? 0 : 23; // _SC_MONOTONIC_CLOCK
}

typedef struct {
    pthread_mutex_t* mutex;
    sem_t* completed;
    int* value;
} worker_context;

static void* worker(void* raw) {
    worker_context* context = (worker_context*)raw;
    for (int i = 0; i < 10000; ++i) {
        if (pthread_mutex_lock(context->mutex) != 0) return (void*)(uintptr_t)0;
        ++*context->value;
        if (pthread_mutex_unlock(context->mutex) != 0) return (void*)(uintptr_t)0;
    }
    sem_post(context->completed);
    return (void*)(uintptr_t)10;
}

int thread_probe(void) {
    pthread_mutex_t mutex = {{0}};
    sem_t completed = {0};
    int value = 0;
    if (pthread_mutex_init(&mutex, 0) != 0) return 30;
    if (sem_init(&completed, 0, 0) != 0) return 31;
    worker_context context = {&mutex, &completed, &value};
    pthread_t first = 0, second = 0;
    if (pthread_create(&first, 0, worker, &context) != 0) return 32;
    if (pthread_create(&second, 0, worker, &context) != 0) return 33;
    if (sem_wait(&completed) != 0 || sem_wait(&completed) != 0) return 34;
    void* first_result = 0;
    void* second_result = 0;
    if (pthread_join(first, &first_result) != 0 || pthread_join(second, &second_result) != 0) return 35;
    if ((uintptr_t)first_result != 10 || (uintptr_t)second_result != 10) return 36;
    if (value != 20000) return 37;
    if (sem_destroy(&completed) != 0) return 38;
    return pthread_mutex_destroy(&mutex) == 0 ? 0 : 39;
}

typedef struct {
    pthread_cond_t* cond;
    pthread_mutex_t* mutex;
    int* value;
} cond_worker_context;

static void* cond_worker(void* raw) {
    cond_worker_context* context = (cond_worker_context*)raw;
    if (pthread_mutex_lock(context->mutex) != 0) return (void*)(uintptr_t)1;
    *context->value = 1;
    if (pthread_cond_signal(context->cond) != 0 || pthread_mutex_unlock(context->mutex) != 0)
        return (void*)(uintptr_t)2;
    return (void*)(uintptr_t)10;
}

int sync_probe(void) {
    pthread_cond_t cond = {{0}};
    pthread_mutex_t mutex = {{0}};
    int value = 0;
    if (pthread_cond_init(&cond, 0) != 0) return 70;
    if (pthread_mutex_init(&mutex, 0) != 0) return 71;
    cond_worker_context context = {&cond, &mutex, &value};
    pthread_t thread = 0;
    if (pthread_create(&thread, 0, cond_worker, &context) != 0) return 72;
    void* result = 0;
    if (pthread_mutex_lock(&mutex) != 0) return 73;
    while (value == 0) {
        if (pthread_cond_wait(&cond, &mutex) != 0) return 74;
    }
    if (pthread_mutex_unlock(&mutex) != 0) return 75;
    if (pthread_join(thread, &result) != 0 || (uintptr_t)result != 10) return 76;
    if (pthread_cond_destroy(&cond) != 0 || pthread_mutex_destroy(&mutex) != 0) return 77;

    pthread_rwlock_t rwlock = {{0}};
    if (pthread_rwlock_init(&rwlock, 0) != 0) return 78;
    if (pthread_rwlock_rdlock(&rwlock) != 0 || pthread_rwlock_unlock(&rwlock) != 0) return 79;
    if (pthread_rwlock_wrlock(&rwlock) != 0 || pthread_rwlock_unlock(&rwlock) != 0) return 80;
    return pthread_rwlock_destroy(&rwlock) == 0 ? 0 : 81;
}

static pthread_once_t once_control = 0;
static int once_count = 0;
static void once_routine(void) {
    ++once_count;
}

int once_probe(void) {
    if (pthread_once(&once_control, once_routine) != 0) return 90;
    if (pthread_once(&once_control, once_routine) != 0) return 91;
    return once_count == 1 ? 0 : 92;
}

int tls_probe(void) {
    pthread_key_t key = 0;
    if (pthread_key_create(&key, 0) != 0) return 100;
    if (pthread_setspecific(key, (void*)(uintptr_t)0xA17E5ULL) != 0) return 101;
    void* value = pthread_getspecific(key);
    if ((uintptr_t)value != (uintptr_t)0xA17E5ULL) return 102;
    return pthread_key_delete(key) == 0 ? 0 : 103;
}

int time_probe(void) {
    android_timespec before = {0, 0};
    android_timespec after = {0, 0};
    android_timespec realtime = {0, 0};
    if (clock_gettime(1, &before) != 0) return 110; // CLOCK_MONOTONIC
    android_timespec sleep_request = {0, 150000000};
    if (nanosleep(&sleep_request, 0) != 0) return 111;
    if (clock_gettime(1, &after) != 0) return 112;
    long delta = (after.sec - before.sec) * 1000000000L + (after.nsec - before.nsec);
    if (delta < 100000000L) return 113; // at least 100 ms
    if (clock_gettime(0, &realtime) != 0) return 114; // CLOCK_REALTIME
    return gettimeofday(0, 0) == 0 ? 0 : 115;
}

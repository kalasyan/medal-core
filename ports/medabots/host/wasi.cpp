// The WASI calls the Medabots module makes, over POSIX. Paths: /app/ and /data/ are the module's two folders and /rom
// the player's file; nothing else is reachable.
#include "meda_host.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <map>
#include <vector>

struct w2c_wasi__snapshot__preview1 {};
typedef struct w2c_wasi__snapshot__preview1 W;
#define WASI(name) w2c_wasi__snapshot__preview1_##name

struct Fd { int fd; bool dir; bool append; std::vector<std::pair<std::string, int>> list; std::string path; };
static std::map<u32, Fd> sFd;
static u32 sNext = 4;
static std::vector<std::string> sArgs;
void meda_wasi_args(const std::vector<std::string> &a) { sArgs = a; }

static u32 err() {
    switch (errno) {
    case ENOENT: return 44;
    case EEXIST: return 20;
    case EACCES: return 2;
    case ENOTDIR: return 54;
    case EISDIR: return 31;
    case ENOTEMPTY: return 55;
    case EINVAL: return 28;
    case ENOSPC: return 51;
    default: return 29;
    }
}
template <class T> static void put(u32 at, T v) { memcpy(meda_mem(at), &v, sizeof v); }
template <class T> static T get(u32 at) { T v; memcpy(&v, meda_mem(at), sizeof v); return v; }

static bool real_path(u32 dir, u32 p, u32 n, std::string &out) {
    std::string s((const char *)meda_mem(p), n);
    size_t i = 0;
    while (i < s.size() && (s[i] == '/' || (s[i] == '.' && (i + 1 == s.size() || s[i + 1] == '/'))))
        i++;
    s = s.substr(i);
    if (("/" + s + "/").find("/../") != std::string::npos)
        return false;
    if (dir != 3) {
        auto it = sFd.find(dir);
        if (it == sFd.end() || !it->second.dir)
            return false;
        return out = it->second.path + "/" + s, true;
    }
    const PackStart &st = *gMedaStart;
    if (s == "rom")
        out = gMedaRom;
    else if (s == "app/patches/medabots.bps")
        out = gMedaPatch;
    else if (s.compare(0, 4, "app/") == 0 || s == "app")
        out = st.app_dir + s.substr(3);
    else if (s.compare(0, 5, "data/") == 0 || s == "data")
        out = st.data_dir + s.substr(4);
    else
        return false;
    return true;
}
static u8 type_of(mode_t m) { return S_ISDIR(m) ? 3 : S_ISREG(m) ? 4 : S_ISCHR(m) ? 2 : 0; }
static void put_stat(u32 at, const struct stat &s) {
    memset(meda_mem(at), 0, 64);
    put<u64>(at + 8, s.st_ino), put<u8>(at + 16, type_of(s.st_mode)), put<u64>(at + 24, s.st_nlink);
    put<u64>(at + 32, s.st_size), put<u64>(at + 40, s.st_atime * 1000000000ull);
    put<u64>(at + 48, s.st_mtime * 1000000000ull), put<u64>(at + 56, s.st_ctime * 1000000000ull);
}

extern "C" {
u32 WASI(args_sizes_get)(W *, u32 n, u32 bytes) {
    u32 b = 0;
    for (auto &a : sArgs)
        b += a.size() + 1;
    return put<u32>(n, sArgs.size()), put<u32>(bytes, b), 0;
}
u32 WASI(args_get)(W *, u32 argv, u32 buf) {
    for (auto &a : sArgs) {
        put<u32>(argv, buf), argv += 4;
        memcpy(meda_mem(buf), a.c_str(), a.size() + 1), buf += a.size() + 1;
    }
    return 0;
}
u32 WASI(environ_sizes_get)(W *, u32 n, u32 b) { return put<u32>(n, 0), put<u32>(b, 0), 0; }
u32 WASI(environ_get)(W *, u32, u32) { return 0; }
u32 WASI(clock_res_get)(W *, u32, u32 out) { return put<u64>(out, 1000), 0; }
u32 WASI(clock_time_get)(W *, u32 id, u64, u32 out) {
    timespec t;
    clock_gettime(id == 0 ? CLOCK_REALTIME : id == 1 ? CLOCK_MONOTONIC : CLOCK_PROCESS_CPUTIME_ID, &t);
    return put<u64>(out, t.tv_sec * 1000000000ull + t.tv_nsec), 0;
}
u32 WASI(random_get)(W *, u32 p, u32 n) {
    int f = open("/dev/urandom", O_RDONLY);
    ssize_t r = read(f, meda_mem(p), n);
    close(f);
    return r == (ssize_t)n ? 0 : 29;
}
u32 WASI(sched_yield)(W *) { return 0; }
void WASI(proc_exit)(W *, u32 code) { meda_exit((int)code); }

u32 WASI(fd_prestat_get)(W *, u32 fd, u32 out) {
    if (fd != 3)
        return 8;
    return put<u32>(out, 0), put<u32>(out + 4, 1), 0;
}
u32 WASI(fd_prestat_dir_name)(W *, u32 fd, u32 p, u32 n) {
    if (fd != 3 || !n)
        return 8;
    return put<u8>(p, '/'), 0;
}
u32 WASI(fd_fdstat_get)(W *, u32 fd, u32 out) {
    memset(meda_mem(out), 0, 24);
    auto it = sFd.find(fd);
    if (fd > 3 && it == sFd.end())
        return 8;
    put<u8>(out, fd < 3 ? 2 : fd == 3 || it->second.dir ? 3 : 4);
    put<u16>(out + 2, fd > 3 && it->second.append ? 1 : 0);
    return put<u64>(out + 8, ~0ull), put<u64>(out + 16, ~0ull), 0;
}
u32 WASI(fd_fdstat_set_flags)(W *, u32, u32) { return 0; }
u32 WASI(fd_fdstat_set_rights)(W *, u32, u64, u64) { return 0; }
u32 WASI(fd_close)(W *, u32 fd) {
    auto it = sFd.find(fd);
    if (it == sFd.end())
        return fd < 4 ? 0 : 8;
    if (it->second.fd >= 0)
        close(it->second.fd);
    return sFd.erase(it), 0;
}
#define FD(v) auto it = sFd.find(fd); if (it == sFd.end() || it->second.dir) return 8; int v = it->second.fd
u32 WASI(fd_read)(W *, u32 fd, u32 iov, u32 n, u32 out) {
    if (fd < 3)
        return put<u32>(out, 0), 0;
    FD(f);
    u32 total = 0;
    for (; n--; iov += 8) {
        u32 len = get<u32>(iov + 4);
        ssize_t r = read(f, meda_mem(get<u32>(iov)), len);
        if (r < 0)
            return err();
        total += (u32)r;
        if ((u32)r < len)
            break;
    }
    return put<u32>(out, total), 0;
}
u32 WASI(fd_write)(W *, u32 fd, u32 iov, u32 n, u32 out) {
    u32 total = 0;
    if (fd == 1 || fd == 2) {
        static std::string line;
        for (; n--; iov += 8) {
            line.append((const char *)meda_mem(get<u32>(iov)), get<u32>(iov + 4)), total += get<u32>(iov + 4);
        }
        for (size_t p; (p = line.find('\n')) != std::string::npos; line.erase(0, p + 1))
            pack::log("game: %s", line.substr(0, p).c_str());
        return put<u32>(out, total), 0;
    }
    FD(f);
    for (; n--; iov += 8) {
        u32 len = get<u32>(iov + 4);
        ssize_t r = len ? write(f, meda_mem(get<u32>(iov)), len) : 0;
        if (r < 0)
            return err();
        total += (u32)r;
        if ((u32)r < len)
            break;
    }
    return put<u32>(out, total), 0;
}
u32 WASI(fd_pread)(W *, u32 fd, u32 iov, u32 n, u64 at, u32 out) {
    FD(f);
    ssize_t r = n ? pread(f, meda_mem(get<u32>(iov)), get<u32>(iov + 4), (off_t)at) : 0;
    return r < 0 ? err() : (put<u32>(out, (u32)r), 0);
}
u32 WASI(fd_pwrite)(W *, u32 fd, u32 iov, u32 n, u64 at, u32 out) {
    FD(f);
    ssize_t r = n ? pwrite(f, meda_mem(get<u32>(iov)), get<u32>(iov + 4), (off_t)at) : 0;
    return r < 0 ? err() : (put<u32>(out, (u32)r), 0);
}
u32 WASI(fd_seek)(W *, u32 fd, u64 off, u32 whence, u32 out) {
    if (fd < 3)
        return 70; // a pipe
    FD(f);
    off_t r = lseek(f, (off_t)off, whence == 0 ? SEEK_SET : whence == 1 ? SEEK_CUR : SEEK_END);
    return r < 0 ? err() : (put<u64>(out, (u64)r), 0);
}
u32 WASI(fd_tell)(W *, u32 fd, u32 out) {
    FD(f);
    return put<u64>(out, (u64)lseek(f, 0, SEEK_CUR)), 0;
}
u32 WASI(fd_sync)(W *, u32 fd) {
    FD(f);
    return fsync(f) ? err() : 0;
}
u32 WASI(fd_datasync)(W *w, u32 fd) { return WASI(fd_sync)(w, fd); }
u32 WASI(fd_filestat_get)(W *, u32 fd, u32 out) {
    struct stat s;
    if (fd < 3)
        return memset(meda_mem(out), 0, 64), put<u8>(out + 16, 2), 0;
    FD(f);
    return fstat(f, &s) ? err() : (put_stat(out, s), 0);
}
u32 WASI(fd_filestat_set_size)(W *, u32 fd, u64 n) {
    FD(f);
    return ftruncate(f, (off_t)n) ? err() : 0;
}
u32 WASI(fd_readdir)(W *, u32 fd, u32 buf, u32 len, u64 cookie, u32 out) {
    auto it = sFd.find(fd);
    if (it == sFd.end() || !it->second.dir)
        return 8;
    auto &l = it->second.list;
    u32 used = 0;
    for (u64 i = cookie; i < l.size() && used < len; i++) {
        u8 e[24 + 256] = {0};
        u32 n = (u32)l[i].first.size();
        u64 next = i + 1;
        if (n > 255)
            continue;
        memcpy(e, &next, 8), memcpy(e + 8, &next, 8), memcpy(e + 16, &n, 4), e[20] = (u8)l[i].second;
        memcpy(e + 24, l[i].first.data(), n);
        u32 k = 24 + n < len - used ? 24 + n : len - used;
        memcpy(meda_mem(buf + used), e, k), used += k;
    }
    return put<u32>(out, used), 0;
}
u32 WASI(path_open)(W *, u32 at, u32, u32 p, u32 n, u32 oflags, u64 rights, u64, u32 fdflags, u32 out) {
    std::string path;
    if (!real_path(at, p, n, path))
        return 44;
    struct stat s;
    bool dir = !stat(path.c_str(), &s) && S_ISDIR(s.st_mode);
    if ((oflags & 2) && !dir)
        return errno == ENOENT ? 44 : 54;
    Fd f = {-1, dir, (fdflags & 1) != 0, {}, path};
    if (dir) {
        DIR *d = opendir(path.c_str());
        if (!d)
            return err();
        while (dirent *e = readdir(d)) {
            struct stat es;
            int t = stat((path + "/" + e->d_name).c_str(), &es) ? 0 : type_of(es.st_mode);
            f.list.push_back({e->d_name, t});
        }
        closedir(d);
    } else {
        bool r = rights & 2, w = rights & 64;
        int fl = (w ? (r ? O_RDWR : O_WRONLY) : O_RDONLY) | (oflags & 1 ? O_CREAT : 0) | (oflags & 4 ? O_EXCL : 0) |
                 (oflags & 8 ? O_TRUNC : 0) | (fdflags & 1 ? O_APPEND : 0);
        f.fd = open(path.c_str(), fl, 0644);
        if (f.fd < 0)
            return err();
    }
    sFd[sNext] = f;
    return put<u32>(out, sNext++), 0;
}
#define PATH(v, at, p, n) std::string v; if (!real_path(at, p, n, v)) return 44
u32 WASI(path_filestat_get)(W *, u32 at, u32, u32 p, u32 n, u32 out) {
    struct stat s;
    PATH(path, at, p, n);
    return stat(path.c_str(), &s) ? err() : (put_stat(out, s), 0);
}
u32 WASI(path_create_directory)(W *, u32 at, u32 p, u32 n) {
    PATH(path, at, p, n);
    return mkdir(path.c_str(), 0755) ? err() : 0;
}
u32 WASI(path_remove_directory)(W *, u32 at, u32 p, u32 n) {
    PATH(path, at, p, n);
    return rmdir(path.c_str()) ? err() : 0;
}
u32 WASI(path_unlink_file)(W *, u32 at, u32 p, u32 n) {
    PATH(path, at, p, n);
    return unlink(path.c_str()) ? err() : 0;
}
u32 WASI(path_rename)(W *, u32 at, u32 p, u32 n, u32 to, u32 q, u32 m) {
    PATH(a, at, p, n);
    PATH(b, to, q, m);
    return rename(a.c_str(), b.c_str()) ? err() : 0;
}
u32 WASI(poll_oneoff)(W *, u32 in, u32 out, u32 n, u32 nev) {
    for (u32 i = 0; i < n; i++, in += 48, out += 32) {
        if (get<u8>(in + 8) == 0)
            usleep((useconds_t)(get<u64>(in + 24) / 1000));
        memset(meda_mem(out), 0, 32);
        put<u64>(out, get<u64>(in)), put<u8>(out + 10, get<u8>(in + 8));
    }
    return put<u32>(nev, n), 0;
}
// not used by the game
u32 WASI(fd_advise)(W *, u32, u64, u64, u32) { return 0; }
u32 WASI(fd_allocate)(W *, u32, u64, u64) { return 52; }
u32 WASI(fd_renumber)(W *, u32, u32) { return 52; }
u32 WASI(fd_filestat_set_times)(W *, u32, u64, u64, u32) { return 0; }
u32 WASI(path_filestat_set_times)(W *, u32, u32, u32, u32, u64, u64, u32) { return 0; }
u32 WASI(path_link)(W *, u32, u32, u32, u32, u32, u32, u32) { return 52; }
u32 WASI(path_readlink)(W *, u32, u32, u32, u32, u32, u32) { return 52; }
u32 WASI(path_symlink)(W *, u32, u32, u32, u32, u32) { return 52; }
u32 WASI(sock_accept)(W *, u32, u32, u32) { return 52; }
u32 WASI(sock_recv)(W *, u32, u32, u32, u32, u32, u32) { return 52; }
u32 WASI(sock_send)(W *, u32, u32, u32, u32, u32) { return 52; }
u32 WASI(sock_shutdown)(W *, u32, u32) { return 52; }
}

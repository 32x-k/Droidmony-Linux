// Runs inside the private PID namespace. When this exits bwrap reaps any
// remaining guest descendants. No host shell or host home inside the sandbox.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <unistd.h>

static void fail(const char *s) { perror(s); _exit(125); }

#include "monitor.h"

int main(int argc, char **argv) {
    if (argc < 2) return 125;
    // Check Mesa's real row pitches in this namespace, before running any
    // firmware code. A package update must not make shared images too small.
    if (getenv("DM_NATIVE_ICD")) {
        pid_t probe = fork();
        if (probe < 0) fail("fork row-probe");
        if (!probe) {
            if (setenv("MESA_SHADER_CACHE_DISABLE","true",1)) fail("cache");
            execl("/dm/row-probe","row-probe",NULL);
            fail("row-probe");
        }
        int status;
        if (waitpid(probe,&status,0)!=probe || !WIFEXITED(status) || WEXITSTATUS(status)!=0) {
            fprintf(stderr,"Unsupported native device or image layout. Try the arm64 renderer.\n");
            return 125;
        }
    }
    const char *inspect_cmd = getenv("DM_INSPECT");
    char *command = inspect_cmd ? strdup(inspect_cmd) : NULL;
    unsetenv("DM_INSPECT");
    int power=getenv("DM_GUEST_POWER")!=NULL;
    unsetenv("DM_GUEST_POWER");
    int audio=getenv("DM_AUDIO")!=NULL;
    unsetenv("DM_AUDIO");
    if (setenv("PWD","/",1)) fail("PWD");
    if (getenv("DM_SYSTEM")) {
        unsetenv("DM_SYSTEM");
        const char *links[][2] = {{"bin","system/bin"}, {"lib","system/lib"},
            {"etc","system/etc"}, {"usr","system/usr"}, {"init","system/bin/init"},
            {"chipset","vendor"}, {NULL,NULL}};
        for (int i=0;links[i][0];i++) {
            if (symlink(links[i][1], links[i][0]) && errno != EEXIST) fail(links[i][0]);
        }
        const char *dirs[] = {"data","dev","log","mnt","mnt/sandbox","mnt/data","updater",
            "eng_system","eng_chipset","module_update","dev/unix","dev/unix/socket",
            "dev/memcg","dev/cpuset","dev/cpuctl","dev/__parameters__","storage","config",
            "cust","tmp","sys",NULL};
        for (int i=0;dirs[i];i++) {
            if (mkdir(dirs[i],0700) && errno != EEXIST) fail(dirs[i]);
        }
    }
    pid_t daemon = fork();
    if (daemon < 0) fail("fork daemon");
    if (!daemon) {
        execl("/dm/qemu-aarch64", "qemu-aarch64", "/dm/msh", "-d", "/box/root", NULL);
        fail("msh -d");
    }
    for (int i = 0; ; i++) {
        if (waitpid(daemon, NULL, WNOHANG) != 0) {
            fprintf(stderr, "msh -d exited before startup\n");
            return 125;
        }
        uint64_t magic = 0;
        int fd = open("/box/run/arena", O_RDONLY | O_CLOEXEC);
        if (fd >= 0) {
            ssize_t n = read(fd, &magic, sizeof(magic));
            close(fd);
            if (n == sizeof(magic) && magic) break;
        }
        if (i > 500) {
            fprintf(stderr, "msh -d startup timeout\n");
            return 125;
        }
        usleep(10000);
    }
    pid_t display = -1;
    if (getenv("DM_DISPLAY")) {
        unsetenv("DM_DISPLAY");
        int ready[2];
        if (pipe(ready)) fail("pipe");
        display = fork();
        if (display < 0) fail("fork scanout");
        if (!display) {
            if (audio && setenv("DM_AUDIO","1",1)) fail("DM_AUDIO");
            close(ready[0]);
            if (dup2(ready[1], STDOUT_FILENO)<0) fail("dup2");
            close(ready[1]);
            execl("/dm/scanout","scanout",NULL);
            fail("scanout");
        }
        close(ready[1]);
        char ch;
        if (read(ready[0],&ch,1)!=1 || ch!='R') {
            fprintf(stderr,"scanout initialization failed\n");
            return 125;
        }
        close(ready[0]);
    }
    pid_t process = fork();
    if (process < 0) fail("fork program");
    if (!process) {
        char **a = calloc((size_t)argc + 3, sizeof(*a));
        if (!a) fail("calloc");
        a[0] = "/dm/qemu-aarch64";
        a[1] = "/dm/msh";
        for (int i = 1; i < argc; i++) a[i + 1] = argv[i];
        execv(a[0], a);
        fail("msh");
    }
    if (argv[1][0]=='1' || (argv[1][0]=='!' && argv[1][1]=='1'))
        return monitor(daemon,process,display,command,power);
    int status;
    pid_t done;
    do { done = wait(&status); } while (done < 0 && errno == EINTR);
    if (done < 0) fail("wait");
    if (done == daemon || done == display) {
        fprintf(stderr, "%s stopped unexpectedly\n",done==daemon?"msh -d":"scanout");
        return 125;
    }
    kill(daemon, SIGTERM);
    waitpid(daemon, NULL, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

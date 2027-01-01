// Only sees the disposable sandbox's PID namespace. Sample totals and the
// executable name; no environment, cmdline arguments or file contents.
#include <dirent.h>
#include <sched.h>
#include <string.h>
#include <time.h>

static long seconds(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) fail("clock_gettime");
    return ts.tv_sec;
}

// Field 14 and 15 in /proc/PID/stat are cumulative user and system ticks.
// Distinguish a busy renderer from a process parked in the event loop.
static unsigned long long cpu_ticks(const char *path) {
    char line[1024];
    FILE *f=fopen(path,"r");
    if (!f) return 0;
    char *s=fgets(line,sizeof line,f);
    fclose(f);
    if (!s || !(s=strrchr(s,')'))) return 0;
    ++s;
    for (int i=3;i<14;i++) {
        s+=strspn(s," ");
        s+=strcspn(s," ");
    }
    unsigned long long user=strtoull(s,&s,10);
    return user+strtoull(s,NULL,10);
}

// llvmpipe threads are inside the translated guest. Count only worker
// threads here, without recording a process's arguments or environment.
static void raster_workers(FILE *out,int pid) {
    char path[96],name[32];
    snprintf(path,sizeof path,"/proc/%d/task",pid);
    DIR *tasks=opendir(path);
    if (!tasks) return;
    struct dirent *ent;
    unsigned workers=0;
    unsigned long long total=0;
    while ((ent=readdir(tasks))) {
        int tid=atoi(ent->d_name);
        if (tid<=0) continue;
        snprintf(path,sizeof path,"/proc/%d/task/%d/comm",pid,tid);
        FILE *f=fopen(path,"r");
        if (!f) continue;
        int is_worker=fgets(name,sizeof name,f) && !strncmp(name,"llvmpipe",8);
        fclose(f);
        if (!is_worker) continue;
        ++workers;
        snprintf(path,sizeof path,"/proc/%d/task/%d/stat",pid,tid);
        total+=cpu_ticks(path);
    }
    closedir(tasks);
    fprintf(out," workers=%u worker_ticks=%llu",workers,total);
}

// Restrict diagnostics to the simulated services and names of their graphics
// libraries. Do not store maps, addresses or the contents of guest memory.
static void describe(int pid, const char *name, long t) {
    if (strcmp(name,"init") && strcmp(name,"render_service") && strcmp(name,"bootanimation") &&
        strcmp(name,"composer_host") && strcmp(name,"allocator_host") &&
        strcmp(name,"appspawn") && strcmp(name,"foundation") &&
        !strstr(name,"sceneboard") && !strstr(name,"hishell") && !strstr(name,"startupguide")) return;
    char path[64], cwd[256], line[1024], previous[256]="";
    snprintf(path,sizeof(path),"/proc/%d/cwd",pid);
    ssize_t n=readlink(path,cwd,sizeof(cwd)-1);
    cwd[n<0?0:n]=0;
    FILE *log=fopen("/box/run/services.log","a");
    if (!log) return;
    fprintf(log,"%ld %d %s cwd=%s",t,pid,name,cwd);
    snprintf(path,sizeof(path),"/proc/%d/stat",pid);
    fprintf(log," ticks=%llu",cpu_ticks(path));
    snprintf(path,sizeof(path),"/proc/%d/task/%d/stat",pid,pid);
    fprintf(log," main=%llu",cpu_ticks(path));
    if (!strcmp(name,"render_service")) raster_workers(log,pid);
    snprintf(path,sizeof(path),"/proc/%d/wchan",pid);
    FILE *wait=fopen(path,"r");
    if (wait) {
        if (fgets(line,sizeof(line),wait)) fprintf(log," wait=%s",line);
        fclose(wait);
    }
    snprintf(path,sizeof(path),"/proc/%d/maps",pid);
    FILE *maps=fopen(path,"r");
    if (maps) {
        while (fgets(line,sizeof(line),maps)) {
            char *base=strrchr(line,'/');
            if (!base || (!strstr(base,"vulkan") && !strstr(base,"libEGL") &&
                 !strstr(base,"libGLES") && !strstr(base,"_vdi_") &&
                 !strstr(base,"lavapipe") && !strstr(base,"mesa-adapter") &&
                 !strstr(base,"libLLVM"))) continue;
            base++;
            base[strcspn(base,"\n")]=0;
            if (!strcmp(previous,base) || strlen(base)>=sizeof(previous)) continue;
            strcpy(previous,base);
            fprintf(log," %s",base);
        }
        fclose(maps);
    }
    fputc('\n',log);
    fclose(log);
}

// Same accounting as Meter.kt. Compare each continuing process with
// itself. RSS includes file mappings shared by many services, so the
// overlay displays RssAnon + VmSwap, separate from the resource guard.
struct counter { int pid; unsigned long long ticks; };
static struct counter last_sample[320];
static int last_count=0;
static long long last_ms=0;

static void publish_sample(long elapsed,struct counter *sample,int n,long private_kb,
                           int samgr,int render,int guide) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    long long ms=(long long)ts.tv_sec*1000+ts.tv_nsec/1000000;
    long hz=sysconf(_SC_CLK_TCK);
    cpu_set_t set;
    int cores=sched_getaffinity(0,sizeof set,&set) ? 0 : CPU_COUNT(&set);
    unsigned long long total=0;
    for (int i=0;i<n;i++) {
        for (int j=0;j<last_count;j++) {
            if (last_sample[j].pid!=sample[i].pid) continue;
            if (sample[i].ticks>=last_sample[j].ticks)
                total+=sample[i].ticks-last_sample[j].ticks;
            break;
        }
    }
    int cpu=-1;
    if (last_ms && ms>last_ms && ms-last_ms<5000 && hz>0 && cores>0) {
        double percent=total*100000.0/(ms-last_ms)/hz/cores;
        cpu=percent>100?100:(int)(percent+0.5);
    }
    last_ms=ms;
    last_count=n;
    memcpy(last_sample,sample,n*sizeof *sample);
    int fd=open("/box/run/meter.new",O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
    if (fd<0) return;
    int ok=dprintf(fd,"%ld %d %d %ld %d %d %d\n",elapsed,n,cpu,private_kb,samgr,render,guide)>0;
    if (close(fd) || !ok || rename("/box/run/meter.new","/box/run/meter"))
        unlink("/box/run/meter.new");
}

static int snapshot(long elapsed, int verbose) {
    DIR *dir = opendir("/proc");
    if (!dir) fail("opendir /proc");
    int count=0, threads=0;
    long rss=0,private_kb=0;
    struct counter sample[320];
    int n=0,samgr=0,render=0,guide=0;
    struct dirent *dent;
    FILE *f = verbose ? fopen("/box/run/tasks.log","a") : NULL;
    if (f) fprintf(f,"--- t=%ld ---\n",elapsed);
    while ((dent=readdir(dir))) {
        int pid=atoi(dent->d_name);
        if (pid<=0) continue;
        char path[64], line[256], name[32]="?";
        snprintf(path,sizeof(path),"/proc/%d/status",pid);
        FILE *status=fopen(path,"r");
        if (!status) continue;
        int nthreads=0, parent=0;
        long kb=0,anon=0,swap=0;
        while(fgets(line,sizeof(line),status)) {
            if (!strncmp(line,"Name:",5)) sscanf(line+5,"%31s",name);
            if (!strncmp(line,"PPid:",5)) sscanf(line+5,"%d",&parent);
            if (!strncmp(line,"Threads:",8)) sscanf(line+8,"%d",&nthreads);
            if (!strncmp(line,"VmRSS:",6)) sscanf(line+6,"%ld",&kb);
            if (!strncmp(line,"RssAnon:",8)) sscanf(line+8,"%ld",&anon);
            if (!strncmp(line,"VmSwap:",7)) sscanf(line+7,"%ld",&swap);
        }
        fclose(status);
        threads+=nthreads;
        rss+=kb;
        count++;
        if (n<320 && kb>0 && pid!=getpid() && strcmp(name,"bwrap")) {
            snprintf(path,sizeof path,"/proc/%d/stat",pid);
            sample[n++]=(struct counter){pid,cpu_ticks(path)};
            private_kb+=anon+swap;
            samgr|=!strcmp(name,"samgr");
            render|=!strcmp(name,"render_service");
            guide|=strstr(name,"startupguide")!=NULL;
        }
        if (f) fprintf(f,"%d %d %d %ld %s\n",pid,parent,nthreads,kb,name);
        if (verbose && kb>0 && elapsed>=15) describe(pid,name,elapsed);
    }
    if (f) fclose(f);
    closedir(dir);
    publish_sample(elapsed,sample,n,private_kb,samgr,render,guide);
    if (verbose) fprintf(stderr,"guest t=%ld processes=%d threads=%d rss-sum=%ld MiB\n",elapsed,count,threads,rss/1024);
    // RSS includes shared mappings. This is a conservative stop condition.
    return count<=320 && threads<=4096 && rss<32L*1024*1024;
}

static pid_t inspect(const char *cmd) {
    pid_t proc=fork();
    if (proc<0) fail("fork inspect");
    if (proc) return proc;
    int fd=open("/box/run/inspect.log",O_WRONLY|O_CREAT|O_APPEND|O_NOFOLLOW,0600);
    if (fd<0) fail("inspect.log");
    dup2(fd,1);
    close(fd);
    execl("/dm/qemu-aarch64","qemu-aarch64","/dm/msh","/box/root",
          "/system/bin/sh","sh","-c",cmd,NULL);
    fail("inspect");
    return -1;
}

// Only the guest power tool runs. runtime/sys.cc translates the final
// RB_POWER_OFF issued by guest init into process exit 43.
static pid_t poweroff_guest(void) {
    pid_t child=fork();
    if (child<0) fail("fork guest shutdown");
    if (!child) {
        alarm(12);
        execl("/dm/qemu-aarch64","qemu-aarch64","/dm/msh","/box/root",
              "/system/bin/reboot","reboot","shutdown",NULL);
        fail("guest shutdown");
    }
    return child;
}

static int monitor(pid_t daemon, pid_t process, pid_t display, const char *cmd, int power) {
    FILE *limit=fopen("/proc/sys/net/unix/max_dgram_qlen","r");
    int capacity;
    if (limit) {
        if (fscanf(limit,"%d",&capacity)==1) fprintf(stderr,"binder queue capacity=%d\n",capacity);
        fclose(limit);
    }
    long start=seconds(), last=-1;
    pid_t inspected=0;
    pid_t stopping=0;
    long requested_at=0;
    for (;;) {
        int status=0;
        pid_t done;
        while ((done=waitpid(-1,&status,WNOHANG))>0) {
            if (done==daemon || done==display) {
                fprintf(stderr,"%s stopped unexpectedly\n",done==daemon?"msh -d":"scanout");
                return 125;
            }
            if (done==process) {
                kill(daemon,SIGTERM);
                if (power && WIFEXITED(status) && WEXITSTATUS(status)==43) {
                    fprintf(stderr,"guest init powered off\n");
                    return 0;
                }
                return WIFEXITED(status) ? WEXITSTATUS(status) : 128+WTERMSIG(status);
            }
            if (done==stopping) fprintf(stderr,"guest power command status=%d\n",status);
            else if (done==inspected) {
                fprintf(stderr,"guest inspection pid=%d status=%d\n",done,status);
                // linux/boot finishes its inspection after the first true
                // boot.completed. Keep the timestamp for viewers opened later.
                if (WIFEXITED(status) && !WEXITSTATUS(status)) {
                    int fd=open("/box/run/checked-at",O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);
                    if (fd>=0) {
                        dprintf(fd,"%ld\n",seconds()-start);
                        close(fd);
                    }
                }
            }
        }
        if (done<0 && errno!=EINTR) fail("waitpid");
        long elapsed=seconds()-start;
        if (elapsed!=last) {
            struct stat st;
            if (power && !stopping && !lstat("/box/run/poweroff",&st) && S_ISREG(st.st_mode)) {
                fprintf(stderr,"guest shutdown requested\n");
                stopping=poweroff_guest();
                requested_at=elapsed;
            }
            if (stopping && elapsed-requested_at>=45) {
                fprintf(stderr,"guest did not power off in 45s\n");
                return 125;
            }
            if (!snapshot(elapsed,elapsed<4 || elapsed%5==0)) {
                fprintf(stderr,"guest resource guard reached\n");
                return 125;
            }
            last=elapsed;
            if (cmd && !inspected && elapsed>=3) {
                inspected=inspect(cmd);
            }
        }
        usleep(100000);
    }
}

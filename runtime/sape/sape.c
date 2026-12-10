#define _POSIX_C_SOURCE 200809L
#include "sape.h"
#include <stdlib.h>
#include <string.h>
#ifdef __vita__
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/cpu.h>
typedef SceUID Lock;
typedef SceUID Gate;
typedef SceUID Thread;
static int lock_init(Lock *l){ *l=sceKernelCreateMutex("sape_lock",0,0,NULL);return *l>=0; }
static void lock(Lock *l){sceKernelLockMutex(*l,1,NULL);}
static void unlock(Lock *l){sceKernelUnlockMutex(*l,1);}
static void lock_del(Lock *l){sceKernelDeleteMutex(*l);}
static int gate_init(Gate *g){*g=sceKernelCreateSema("sape_wake",0,0,1,NULL);return *g>=0;}
static void gate_wait(Gate *g){sceKernelWaitSema(*g,1,NULL);}
static void gate_post(Gate *g){sceKernelSignalSema(*g,1);}
static void gate_del(Gate *g){sceKernelDeleteSema(*g);}
static void nap(void){sceKernelDelayThread(1000);}
uint64_t sape_now_us(void){return (uint64_t)sceKernelGetSystemTimeWide();}
static int cpu_id(void){return sceKernelGetCpuId();}
static int probe_thread(SceSize n,void *p){(void)n;(void)p;return cpu_id()==3?73:0;}
int sape_probe_extra_core(void){
    SceUID t=sceKernelCreateThread("sape_cpu3_probe",probe_thread,0x10000100,0x4000,0,0x80000,NULL);
    if(t<0)return 0;
    if(sceKernelStartThread(t,0,NULL)<0){sceKernelDeleteThread(t);return 0;}
    int result=0; SceUInt timeout=200000;
    int ok=sceKernelWaitThreadEnd(t,&result,&timeout);
    /* If the system starves the finite probe, do not use CPU3. No pointer to caller data is retained. */
    sceKernelDeleteThread(t);
    return ok>=0 && result==73;
}
#else
#include <pthread.h>
#include <semaphore.h>
#include <time.h>
#include <errno.h>
typedef pthread_mutex_t Lock;
typedef sem_t Gate;
typedef pthread_t Thread;
static int lock_init(Lock *l){return pthread_mutex_init(l,NULL)==0;}
static void lock(Lock *l){pthread_mutex_lock(l);}
static void unlock(Lock *l){pthread_mutex_unlock(l);}
static void lock_del(Lock *l){pthread_mutex_destroy(l);}
static int gate_init(Gate *g){return sem_init(g,0,0)==0;}
static void gate_wait(Gate *g){while(sem_wait(g)<0 && errno==EINTR){}}
static void gate_post(Gate *g){sem_post(g);}
static void gate_del(Gate *g){sem_destroy(g);}
static void nap(void){struct timespec t={0,1000000};nanosleep(&t,NULL);}
uint64_t sape_now_us(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000u+t.tv_nsec/1000u;}
static int cpu_id(void){return -1;} /* host CPU numbering is not Vita numbering */
int sape_probe_extra_core(void){return 0;}
#endif

#define CAP 256u
#define MAXW 3u
typedef struct {SapeJob jobs[CAP];unsigned head,len;} Queue;
typedef struct { struct Sape *s; unsigned index; Gate gate; Thread thread; int wake_pending; } Worker;
struct Sape {
    Lock mutex; Worker w[MAXW]; Queue q[3]; SapeStats stats;
    uint32_t budget; int closing,stop;
};
static void notify(Sape *s){
    for(unsigned i=0;i<s->stats.workers;i++){
        Worker *w=&s->w[i];
        if(!w->wake_pending){w->wake_pending=1;gate_post(&w->gate);}
    }
}
static int take(Worker *w,SapeJob *j){
    Sape *s=w->s;
    if(w->index>=s->stats.active_workers && !s->closing)return 0;
    for(unsigned p=0;p<3;p++){
        Queue *q=&s->q[p];
        /* Keep system-reserved CPU3 off the critical path, even during shutdown. */
        if(w->index==2 && p==SAPE_CRITICAL)continue;
        if(!q->len)continue;
        SapeJob candidate=q->jobs[q->head];
        if(p==SAPE_BACKGROUND && !s->closing && candidate.estimate_us>s->budget)continue;
        if(p==SAPE_BACKGROUND && !s->closing)s->budget-=candidate.estimate_us;
        q->head=(q->head+1)%CAP;q->len--;s->stats.queued--;s->stats.running++;
        *j=candidate;return 1;
    }
    return 0;
}
static void run_worker(Worker *w){
    Sape *s=w->s;
    for(;;){
        gate_wait(&w->gate);
        lock(&s->mutex);w->wake_pending=0;
        for(;;){
            SapeJob j;
            if(s->stop){unlock(&s->mutex);return;}
            if(!take(w,&j)){unlock(&s->mutex);break;}
            unlock(&s->mutex);
            int cpu=cpu_id();uint64_t start=sape_now_us();j.fn(j.arg);uint64_t elapsed=sape_now_us()-start;
            lock(&s->mutex);
            s->stats.running--;s->stats.completed[j.priority]++;
            s->stats.worker_jobs[w->index]++;s->stats.worker_busy_us[w->index]+=elapsed;
            if(cpu>=0 && cpu<4)s->stats.cpu_samples[cpu]++;
            if(elapsed>s->stats.max_job_us)s->stats.max_job_us=elapsed;
        }
    }
}
#ifdef __vita__
static int worker_entry(SceSize n,void *p){(void)n;Worker *w;memcpy(&w,p,sizeof(w));run_worker(w);return 0;}
static int start_worker(Worker *w){
    int mask=w->index==2?0x80000:(SCE_KERNEL_CPU_MASK_USER_1|SCE_KERNEL_CPU_MASK_USER_2);
    w->thread=sceKernelCreateThread("sape_worker",worker_entry,w->index==2?0x10000120:0x10000100,0x10000,0,mask,NULL);
    if(w->thread<0)return 0;
    Worker *ptr=w;
    if(sceKernelStartThread(w->thread,sizeof(ptr),&ptr)<0){sceKernelDeleteThread(w->thread);return 0;}
    return 1;
}
static void join_worker(Worker *w){sceKernelWaitThreadEnd(w->thread,NULL,NULL);sceKernelDeleteThread(w->thread);}
#else
static void *worker_entry(void *p){run_worker(p);return NULL;}
static int start_worker(Worker *w){return pthread_create(&w->thread,NULL,worker_entry,w)==0;}
static void join_worker(Worker *w){pthread_join(w->thread,NULL);}
#endif
Sape *sape_open(int allow_extra){
    Sape *s=calloc(1,sizeof(*s));if(!s)return NULL;
    if(!lock_init(&s->mutex)){free(s);return NULL;}
    unsigned requested=2u+(allow_extra && sape_probe_extra_core());
    s->budget=0;
    for(unsigned i=0;i<requested;i++){
        Worker *w=&s->w[i];w->s=s;w->index=i;
        if(!gate_init(&w->gate))break;
        if(!start_worker(w)){gate_del(&w->gate);break;}
        s->stats.workers++;
    }
    s->stats.extra_core=s->stats.workers==3;
    s->stats.active_workers=s->stats.workers;
    if(s->stats.workers<2){sape_close(s);return NULL;}
    return s;
}
int sape_submit(Sape *s,SapeJob j){
    if(!s || !j.fn || j.priority>=3 || !j.estimate_us)return 0;
    lock(&s->mutex);Queue *q=&s->q[j.priority];
    if(s->closing || q->len==CAP){s->stats.rejected++;unlock(&s->mutex);return 0;}
    q->jobs[(q->head+q->len)%CAP]=j;q->len++;s->stats.queued++;
    if(s->stats.queued>s->stats.peak_queue)s->stats.peak_queue=s->stats.queued;
    notify(s);unlock(&s->mutex);return 1;
}
void sape_frame(Sape *s,uint32_t last,uint32_t target,uint32_t budget){
    if(!s || !target)return;
    lock(&s->mutex);
    s->budget=last>=target?0:budget;
    if(last<target && s->budget>target-last)s->budget=target-last;
    /* All normal workers stay available for critical work. CPU3 handles only optional work,
       and sleeps when frame pressure or backlog makes that preferable. */
    s->stats.active_workers=s->stats.workers;
    if(s->stats.extra_core && (s->stats.queued<2 || (last>=target && !s->q[SAPE_NORMAL].len)))
        s->stats.active_workers=2;
    notify(s);unlock(&s->mutex);
}
int sape_idle(Sape *s,uint32_t timeout){
    if(!s)return 0;
    uint64_t start=sape_now_us();
    for(;;){
        lock(&s->mutex);int done=!s->stats.queued&&!s->stats.running;unlock(&s->mutex);
        if(done)return 1;
        if(sape_now_us()-start>=timeout)return 0;
        nap();
    }
}
void sape_stats(Sape *s,SapeStats *out){if(s&&out){lock(&s->mutex);*out=s->stats;unlock(&s->mutex);}}
void sape_close(Sape *s){
    if(!s)return;
    lock(&s->mutex);s->closing=1;s->stats.active_workers=s->stats.workers;notify(s);unlock(&s->mutex);
    while(!sape_idle(s,1000000)){} /* Drain accepted jobs. Callbacks must terminate. */
    lock(&s->mutex);s->stop=1;notify(s);unlock(&s->mutex);
    for(unsigned i=0;i<s->stats.workers;i++){join_worker(&s->w[i]);gate_del(&s->w[i].gate);}
    lock_del(&s->mutex);free(s);
}

#include "sape.h"
#include "lab.h"
#include <inttypes.h>
#define N 96
typedef struct {uint32_t input,result;} Work;
static void task(void *p){Work *w=p;uint32_t x=w->input;for(unsigned i=0;i<20000;i++)x=(x^(x>>13))*1664525u+1013904223u;w->result=x;}
static int suite(FILE *log,int allow_extra){
    Work serial[N],parallel[N];
    for(unsigned i=0;i<N;i++){serial[i]=(Work){i+1,0};parallel[i]=serial[i];}
    uint64_t start=sape_now_us();
    for(unsigned i=0;i<N;i++)task(&serial[i]);
    uint64_t serial_us=sape_now_us()-start;
    Sape *s=sape_open(allow_extra);
    if(!s){fprintf(log,"FAIL pool creation\n");return 1;}
    SapeStats st={0};sape_stats(s,&st);
    fprintf(log,"workers=%u extra_core=%u\n",st.workers,st.extra_core);
    int fail=0;
    sape_frame(s,40000,33333,5000);
    for(unsigned i=0;i<8;i++)if(!sape_submit(s,(SapeJob){task,&parallel[i],SAPE_BACKGROUND,100}))fail=1;
    if(sape_idle(s,20000))fail=1; /* blocked background must stay pending */
    sape_stats(s,&st);if(st.completed[SAPE_BACKGROUND]!=0)fail=1;
    start=sape_now_us();
    for(unsigned i=8;i<N;i++)if(!sape_submit(s,(SapeJob){task,&parallel[i],i%2?SAPE_CRITICAL:SAPE_NORMAL,100}))fail=1;
    sape_frame(s,1000,33333,10000);
    if(!sape_idle(s,5000000))fail=1;
    uint64_t pool_us=sape_now_us()-start;
    sape_stats(s,&st);
    if(st.completed[0]+st.completed[1]+st.completed[2]!=N||st.completed[2]!=8||st.queued||st.running)fail=1;
    for(unsigned i=0;i<N;i++)if(serial[i].result!=parallel[i].result)fail=1;
    fprintf(log,"serial_us=%" PRIu64 " pool_us=%" PRIu64 " synthetic_only=1\n",serial_us,pool_us);
    fprintf(log,"completed=%" PRIu64 ",%" PRIu64 ",%" PRIu64 " rejected=%" PRIu64 " peak_queue=%" PRIu64 " max_job_us=%" PRIu64 "\n",st.completed[0],st.completed[1],st.completed[2],st.rejected,st.peak_queue,st.max_job_us);
    for(unsigned i=0;i<3;i++)fprintf(log,"worker%u jobs=%" PRIu64 " busy_us=%" PRIu64 "\n",i,st.worker_jobs[i],st.worker_busy_us[i]);
    for(unsigned i=0;i<4;i++)fprintf(log,"cpu%u sampled_jobs=%" PRIu64 "\n",i,st.cpu_samples[i]);
    sape_close(s);fprintf(log,"RESULT=%s\n",fail?"FAIL":"PASS");fflush(log);return fail;
}
int sape_lab(FILE *log,int allow_extra){return suite(log,allow_extra);}

#ifndef SCARFACE_SAPE_H
#define SCARFACE_SAPE_H
#include <stdint.h>
#include <stddef.h>
typedef struct Sape Sape;
enum { SAPE_CRITICAL, SAPE_NORMAL, SAPE_BACKGROUND, SAPE_PRIORITIES };
typedef void (*SapeFn)(void *);
typedef struct { SapeFn fn; void *arg; unsigned priority; uint32_t estimate_us; } SapeJob;
typedef struct {
    unsigned workers, extra_core, active_workers, queued, running;
    uint64_t completed[3], worker_jobs[3], worker_busy_us[3], rejected;
    uint64_t cpu_samples[4], peak_queue, max_job_us;
} SapeStats;
/* Owner retains job arguments until idle. Jobs must be independent and may not wait on this pool.
   One owner calls frame/close; submit and stats can be used by producers. */
Sape *sape_open(int allow_extra);
int sape_submit(Sape *s, SapeJob job);
void sape_frame(Sape *s, uint32_t last_frame_us, uint32_t target_us, uint32_t background_budget_us);
int sape_idle(Sape *s, uint32_t timeout_us);
void sape_stats(Sape *s, SapeStats *out);
void sape_close(Sape *s);
uint64_t sape_now_us(void);
int sape_probe_extra_core(void);
#endif

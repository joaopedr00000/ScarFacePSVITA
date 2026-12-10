#include "lab.h"
#include "sape.h"
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
int main(void){
    sceIoMkdir("ux0:data/scarface",0777);
    sceIoMkdir("ux0:data/scarface/lab",0777);
    FILE *log=fopen("ux0:data/scarface/lab/sape-b003.log","w");
    if(!log){sceKernelExitProcess(1);return 1;}
    fprintf(log,"SAPE B003 hardware diagnostic; no game code\n");
    int extra=sape_probe_extra_core();
    fprintf(log,"cpu3_probe=%d\nBASELINE\n",extra);fflush(log);
    int result=sape_lab(log,0);
    if(extra){fprintf(log,"OPTIONAL_CPU3\n");fflush(log);result|=sape_lab(log,1);}
    fprintf(log,"FINAL=%s\n",result?"FAIL":"PASS");fclose(log);
    sceKernelDelayThread(2000000);sceKernelExitProcess(result);return result;
}

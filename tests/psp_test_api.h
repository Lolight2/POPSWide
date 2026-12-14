#ifndef POPSWIDE_PSP_TEST_API_H
#define POPSWIDE_PSP_TEST_API_H
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
typedef int SceUID;
typedef unsigned int SceSize;
typedef int64_t SceOff;
typedef struct { char d_name[256]; } SceIoDirent;
typedef struct { unsigned int Buttons; } SceCtrlData;
typedef struct { char title_id[16]; } SceGameInfo;
typedef struct { unsigned short attribute;unsigned char version[2]; unsigned int modid,gp_value,text_addr, text_size, nsegment, segmentaddr[4], segmentsize[4]; } SceModule;
typedef struct { unsigned int size, startaddr, memsize, attr; } PspSysmemPartitionInfo;
#define PSP_MODULE_INFO(...)
#define PSP_CTRL_LTRIGGER 0x100
#define PSP_CTRL_RTRIGGER 0x200
#define PSP_CTRL_SELECT 1
#define PSP_CTRL_START 8
#define PSP_O_RDONLY 1
#define PSP_O_WRONLY 2
#define PSP_O_CREAT 4
#define PSP_O_APPEND 8
#define PSP_O_RDWR 16
#define PSP_O_EXCL 0x0800
#define PSP_SEEK_SET 0
#define PSP_SEEK_END 2
#define PSP_DISPLAY_SETBUF_IMMEDIATE 0
#define PSP_DISPLAY_SETBUF_NEXTFRAME 1
#define PSP_SMEM_Low 0
#define PSP_INIT_KEYCONFIG_POPS 0x300
int sceIoDevctl(const char *, unsigned int, void *, int, void *, int);
int sceKernelApplicationType(void);
#define PSP_SMEM_High 1
#define PSP_THREAD_ATTR_USER 0x80000000U
SceUID sceIoOpen(const char *, int, int);
int sceIoRead(SceUID, void *, unsigned int);
int sceIoWrite(SceUID, const void *, unsigned int);
int sceIoClose(SceUID);
SceUID sceIoDopen(const char *);
int sceIoDread(SceUID,SceIoDirent *);
int sceIoDclose(SceUID);
SceOff sceIoLseek(SceUID, SceOff, int);
unsigned int sceKernelGetSystemTimeLow(void);
unsigned int sceKernelDevkitVersion(void);
int sceKernelGetModel(void);
const char *sceKernelInitFileName(void);
SceGameInfo *sceKernelGetGameInfo(void);
SceModule *sceKernelFindModuleByName(const char *);
int sceKernelQueryMemoryPartitionInfo(int, PspSysmemPartitionInfo *);
int sceKernelDelayThread(unsigned int);
int sceCtrlPeekBufferPositive(SceCtrlData *, int);
void sceKernelDcacheWritebackInvalidateRange(void *, unsigned int);
void sceKernelIcacheInvalidateRange(void *, unsigned int);
int sceDisplayGetFrameBuf(void **, int *, int *, int);
void *sceGeEdramGetAddr(void);
unsigned int sceGeEdramGetSize(void);
SceUID sceKernelCreateThread(const char *, int (*)(SceSize, void *), int, unsigned int, int, void *);
int sceKernelStartThread(SceUID, SceSize, void *);
int sceKernelDeleteThread(SceUID);
int sceKernelWaitThreadEnd(SceUID, void *);
SceUID sceKernelAllocPartitionMemory(int,const char *,int,unsigned int,void *);
void *sceKernelGetBlockHeadAddr(SceUID);
int sceKernelFreePartitionMemory(SceUID);
int sceKernelGetThreadExitStatus(SceUID);
int sceKernelTerminateDeleteThread(SceUID);
unsigned int sceKernelCpuSuspendIntr(void);
void sceKernelCpuResumeIntr(unsigned int);
void prnt(void (*)(void *, int), void *, const char *, va_list);
#endif

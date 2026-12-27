// The few file calls of the VitaSDK that src/files.c uses, for tests/test-files.c.
#pragma once

#include <stdint.h>
#include <stdlib.h>

typedef int     SceUID;
typedef int64_t SceOff;

typedef struct SceIoStat
{
	SceOff st_size;
} SceIoStat;

typedef struct SceIoDevInfo
{
	SceOff free_size;
} SceIoDevInfo;

enum
{
	SCE_O_RDONLY = 1,
	SCE_O_WRONLY = 2,
	SCE_O_CREAT  = 0x200,
	SCE_O_EXCL   = 0x800,
	SCE_SEEK_SET = 0,
	SCE_CST_SIZE = 4,
};

SceUID sceIoOpen( const char* path, int flags, int mode );
SceOff sceIoLseek( SceUID file, SceOff at, int from );
int    sceIoRead( SceUID file, void* to, unsigned len );
int    sceIoWrite( SceUID file, const void* from, unsigned len );
int    sceIoSyncByFd( SceUID file, int flag );
int    sceIoClose( SceUID file );
int    sceIoGetstat( const char* path, SceIoStat* stat );
int    sceIoChstat( const char* path, SceIoStat* stat, int what );
int    sceIoSync( const char* device, unsigned flag );
int    sceIoRename( const char* from, const char* to );
int    sceIoRemove( const char* path );
int    sceIoDevctl( const char* device, unsigned command, const void* in, int in_len, void* out, int out_len );

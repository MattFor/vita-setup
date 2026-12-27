// The file calls of the console against a made-up kernel: short reads and writes, and each call that can fail.
#include "../src/files.h"

#include <psp2/io/fcntl.h>
#include <stdio.h>
#include <string.h>

#define FILE_A "ur0:tai/a"
#define FILE_B "ur0:tai/b"

#define CHECK( what )                                                    \
	do                                                                   \
	{                                                                    \
		if ( !( what ) )                                                 \
		{                                                                \
			fprintf( stderr, "%s:%d: %s\n", __FILE__, __LINE__, #what ); \
			exit( 1 );                                                   \
		}                                                                \
	} while ( 0 )

enum call
{
	NOTHING,
	OPEN,
	SEEK,
	READ,
	WRITE,
	SYNC_FILE,
	CLOSE,
	STAT,
	SIZE,
	SYNC,
	RENAME,
	REMOVE,
	SPACE,
};

static struct
{
	bool   there;
	char   data[64];
	SceOff len;
} file[2];
static enum call fails;
static int       error, opened, open_file;
static SceOff    place;

static int which( const char* path )
{
	return strcmp( path, FILE_A ) == 0 ? 0 : 1;
}

static bool failing( enum call call )
{
	return fails == call;
}

SceUID sceIoOpen( const char* path, int flags, int mode )
{
	( void )mode;
	int at = which( path );
	if ( failing( OPEN ) )
	{
		return error;
	}
	if ( !file[at].there && !( flags & SCE_O_CREAT ) )
	{
		return 0x80010002;
	}
	if ( file[at].there && ( flags & SCE_O_EXCL ) )
	{
		return 0x80010011;
	}
	file[at].there = true;
	open_file      = at;
	opened++;
	return 7;
}

SceOff sceIoLseek( SceUID id, SceOff at, int from )
{
	( void )id;
	( void )from;
	return failing( SEEK ) ? error : ( place = at );
}

// Both take three bytes at most, as a kernel may.
int sceIoRead( SceUID id, void* to, unsigned len )
{
	( void )id;
	SceOff left = place < file[open_file].len ? file[open_file].len - place : 0;
	len         = len < 3 ? len : 3;
	len         = len < left ? len : left;
	memcpy( to, file[open_file].data + ( len ? place : 0 ), len );
	place += len;
	return failing( READ ) ? error : ( int )len;
}

int sceIoWrite( SceUID id, const void* from, unsigned len )
{
	( void )id;
	if ( failing( WRITE ) )
	{
		return error;
	}
	len = len < 3 ? len : 3;
	memcpy( file[open_file].data + place, from, len );
	place += len;
	file[open_file].len = place > file[open_file].len ? place : file[open_file].len;
	return len;
}

int sceIoSyncByFd( SceUID id, int flag )
{
	( void )id;
	( void )flag;
	return failing( SYNC_FILE ) ? error : 0;
}

int sceIoClose( SceUID id )
{
	( void )id;
	opened--;
	return failing( CLOSE ) ? error : 0;
}

int sceIoGetstat( const char* path, SceIoStat* stat )
{
	stat->st_size = file[which( path )].len;
	return failing( STAT ) ? error : file[which( path )].there ? 0
	                                                           : ( int )0x80010002;
}

int sceIoChstat( const char* path, SceIoStat* stat, int what )
{
	( void )what;
	if ( failing( SIZE ) )
	{
		return error;
	}
	file[which( path )].len = stat->st_size;
	return 0;
}

int sceIoSync( const char* device, unsigned flag )
{
	( void )flag;
	CHECK( strcmp( device, "ur0:" ) == 0 );
	return failing( SYNC ) ? error : 0;
}

int sceIoRename( const char* from, const char* to )
{
	if ( failing( RENAME ) )
	{
		return error;
	}
	file[which( to )]         = file[which( from )];
	file[which( from )].there = false;
	return 0;
}

int sceIoRemove( const char* path )
{
	if ( failing( REMOVE ) || !file[which( path )].there )
	{
		return failing( REMOVE ) ? error : ( int )0x80010002;
	}
	file[which( path )].there = false;
	return 0;
}

int sceIoDevctl( const char* device, unsigned command, const void* in, int in_len, void* out, int out_len )
{
	( void )device;
	( void )command;
	( void )in;
	( void )in_len;
	( void )out_len;
	( ( SceIoDevInfo* )out )->free_size = 5000000000;
	return failing( SPACE ) ? error : 0;
}

static void fresh( enum call call, int code )
{
	memset( file, 0, sizeof( file ) );
	file[0].there = true;
	file[0].len   = 10;
	memcpy( file[0].data, "0123456789", 10 );
	fails = call;
	error = code;
}

int main( void )
{
	const struct fs* fs    = &console_files;
	const int        other = 0x80010005, full = 0x8001001C;
	char             text[32];

	fresh( NOTHING, 0 );
	CHECK( fs->read( NULL, FILE_A, 0, text, sizeof( text ) ) == 10 && memcmp( text, "0123456789", 10 ) == 0 );
	CHECK( fs->read( NULL, FILE_A, 4, text, 5 ) == 5 && memcmp( text, "45678", 5 ) == 0 );
	CHECK( fs->read( NULL, FILE_A, 99, text, 5 ) == 0 );
	CHECK( fs->read( NULL, FILE_B, 0, text, 5 ) == FS_MISSING );
	CHECK( fs->write( NULL, FILE_A, 8, "abcdefg", 7 ) == 0 && file[0].len == 15 && memcmp( file[0].data, "01234567abcdefg", 15 ) == 0 );
	CHECK( fs->write( NULL, FILE_B, 0, "x", 1 ) == FS_MISSING );
	CHECK( fs->create( NULL, FILE_A ) == FS_EXISTS && fs->create( NULL, FILE_B ) == 0 && file[1].there );
	CHECK( fs->rename( NULL, FILE_A, FILE_B ) == FS_EXISTS && file[0].there );
	CHECK( fs->remove( NULL, FILE_B ) == 0 && fs->remove( NULL, FILE_B ) == FS_MISSING );
	CHECK( fs->rename( NULL, FILE_A, FILE_B ) == 0 && !file[0].there && file[1].len == 15 );
	CHECK( fs->resize( NULL, FILE_B, 3 ) == 0 && file[1].len == 3 );
	CHECK( fs->space( NULL ) == 5000000000 );

	int checks = 0;
	for ( enum call call = OPEN; call <= SPACE; call++, checks++ )
	{
		fresh( call, other );
		CHECK( ( fs->read( NULL, FILE_A, 0, text, 5 ) == FS_ERROR ) == ( call == OPEN || call == SEEK || call == READ ) );
		CHECK( ( fs->write( NULL, FILE_A, 0, "xyz", 3 ) == FS_ERROR ) == ( call >= OPEN && call <= CLOSE && call != READ ) );
		CHECK( ( fs->resize( NULL, FILE_A, 3 ) == FS_ERROR ) == ( call == SIZE ) );
		CHECK( ( fs->sync( NULL ) == FS_ERROR ) == ( call == SYNC ) );
		// A name whose state is not known counts as taken.
		CHECK( fs->rename( NULL, FILE_A, FILE_B ) == ( call == STAT ? FS_EXISTS : call == RENAME ? FS_ERROR
		                                                                                         : 0 ) );
		fresh( call, other );
		CHECK( ( fs->remove( NULL, FILE_A ) == FS_ERROR ) == ( call == REMOVE ) );
		CHECK( ( fs->space( NULL ) == -1 ) == ( call == SPACE ) );
		CHECK( opened == 0 );
	}
	fresh( WRITE, full );
	CHECK( fs->write( NULL, FILE_A, 0, "xyz", 3 ) == FS_FULL );
	fresh( WRITE, 0 );
	CHECK( fs->write( NULL, FILE_A, 0, "xyz", 3 ) == FS_FULL );
	printf( "files: %d calls that fail, each one reported: all right\n", checks );
}

// SHA-256 as in FIPS 180-4.
#include "sha256.h"

#include <string.h>

static uint32_t turn( uint32_t x, int n )
{
	return x >> n | x << ( 32 - n );
}

static void mix( struct sha256* sha )
{
	static const uint32_t k[64] = {
		0x428a2f98,
		0x71374491,
		0xb5c0fbcf,
		0xe9b5dba5,
		0x3956c25b,
		0x59f111f1,
		0x923f82a4,
		0xab1c5ed5,
		0xd807aa98,
		0x12835b01,
		0x243185be,
		0x550c7dc3,
		0x72be5d74,
		0x80deb1fe,
		0x9bdc06a7,
		0xc19bf174,
		0xe49b69c1,
		0xefbe4786,
		0x0fc19dc6,
		0x240ca1cc,
		0x2de92c6f,
		0x4a7484aa,
		0x5cb0a9dc,
		0x76f988da,
		0x983e5152,
		0xa831c66d,
		0xb00327c8,
		0xbf597fc7,
		0xc6e00bf3,
		0xd5a79147,
		0x06ca6351,
		0x14292967,
		0x27b70a85,
		0x2e1b2138,
		0x4d2c6dfc,
		0x53380d13,
		0x650a7354,
		0x766a0abb,
		0x81c2c92e,
		0x92722c85,
		0xa2bfe8a1,
		0xa81a664b,
		0xc24b8b70,
		0xc76c51a3,
		0xd192e819,
		0xd6990624,
		0xf40e3585,
		0x106aa070,
		0x19a4c116,
		0x1e376c08,
		0x2748774c,
		0x34b0bcb5,
		0x391c0cb3,
		0x4ed8aa4a,
		0x5b9cca4f,
		0x682e6ff3,
		0x748f82ee,
		0x78a5636f,
		0x84c87814,
		0x8cc70208,
		0x90befffa,
		0xa4506ceb,
		0xbef9a3f7,
		0xc67178f2
	};
	uint32_t w[64], v[8];
	for ( int i = 0; i < 16; i++ )
	{
		const uint8_t* b = sha->block + 4 * i;
		w[i]             = ( uint32_t )b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3];
	}
	for ( int i = 16; i < 64; i++ )
	{
		uint32_t a = w[i - 15], b = w[i - 2];
		w[i] = w[i - 16] + ( turn( a, 7 ) ^ turn( a, 18 ) ^ a >> 3 ) + w[i - 7] + ( turn( b, 17 ) ^ turn( b, 19 ) ^ b >> 10 );
	}
	memcpy( v, sha->state, sizeof( v ) );
	for ( int i = 0; i < 64; i++ )
	{
		uint32_t a = v[0], e = v[4];
		uint32_t one = v[7] + ( turn( e, 6 ) ^ turn( e, 11 ) ^ turn( e, 25 ) ) + ( ( e & v[5] ) ^ ( ~e & v[6] ) ) + k[i] + w[i];
		uint32_t two = ( turn( a, 2 ) ^ turn( a, 13 ) ^ turn( a, 22 ) ) + ( ( a & v[1] ) ^ ( a & v[2] ) ^ ( v[1] & v[2] ) );
		memmove( v + 1, v, 7 * sizeof( *v ) );
		v[4] += one;
		v[0] = one + two;
	}
	for ( int i = 0; i < 8; i++ )
	{
		sha->state[i] += v[i];
	}
}

void sha256_start( struct sha256* sha )
{
	*sha = ( struct sha256 ){ .state = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 } };
}

void sha256_add( struct sha256* sha, const void* data, uint32_t len )
{
	const uint8_t* from = data;
	while ( len )
	{
		uint32_t at = sha->bytes % 64, take = 64 - at < len ? 64 - at : len;
		memcpy( sha->block + at, from, take );
		sha->bytes += take;
		from += take;
		len -= take;
		if ( at + take == 64 )
		{
			mix( sha );
		}
	}
}

void sha256_hex( struct sha256* sha, char hex[65] )
{
	uint64_t bits = sha->bytes * 8;
	uint8_t  size[8];
	for ( int i = 0; i < 8; i++ )
	{
		size[i] = bits >> ( 56 - 8 * i );
	}
	sha256_add( sha, "\x80", 1 );
	while ( sha->bytes % 64 != 56 )
	{
		sha256_add( sha, "", 1 );
	}
	sha256_add( sha, size, 8 );
	for ( int i = 0; i < 64; i++ )
	{
		hex[i] = "0123456789abcdef"[sha->state[i / 8] >> ( 28 - i % 8 * 4 ) & 15];
	}
	hex[64] = 0;
}

#pragma once

#include <stdint.h>

struct sha256
{
	uint32_t state[8];
	uint64_t bytes;
	uint8_t  block[64];
};

void sha256_start( struct sha256* sha );
void sha256_add( struct sha256* sha, const void* data, uint32_t len );
void sha256_hex( struct sha256* sha, char hex[65] );

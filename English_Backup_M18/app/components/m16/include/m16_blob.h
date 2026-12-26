#pragma once
#include <stddef.h>
#include <stdint.h>
uint32_t m16_crc_bytes(const void *,size_t);
int m16_blob_pack(const void *,size_t,void *,size_t,size_t *);
int m16_blob_unpack(const void *,size_t,void *,size_t,size_t *);

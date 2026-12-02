#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "esp_flash.h"
#include "esp_psram.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
void diagnostics_status(void) {
    uint32_t bytes=0;esp_err_t err=esp_flash_get_size(NULL,&bytes);
    if(err==ESP_OK)printf("FLASH SIZE %lu bytes %s\n",(unsigned long)bytes,bytes==16*1024*1024?"EXPECTED_N16":"SIZE_MISMATCH");
    else printf("FLASH SIZE ERROR %s\n",esp_err_to_name(err));
    printf("PSRAM TOTAL %u bytes\n",(unsigned)esp_psram_get_size());
    printf("PSRAM FREE %u bytes\n",(unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    printf("HEAP FREE %u bytes\n",(unsigned)esp_get_free_heap_size());
    printf("INTERNAL HEAP FREE %u bytes MIN %u LARGEST %u\n",(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),(unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
    printf("PSRAM STATUS %s\n",esp_psram_is_initialized()?(esp_psram_get_size()==8*1024*1024?"READY_R8":"SIZE_MISMATCH"):"FAIL_NOT_FOUND");
    printf("HEAP INTEGRITY %s\n",heap_caps_check_integrity_all(true)?"PASS":"FAIL");
}
void diagnostics_memory_test(void) {
    /* Scratch allocations only; no flash writes and no access outside allocated RAM. */
    const size_t n=16384;volatile uint32_t *p=heap_caps_malloc(n*sizeof(*p),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!p){printf("PSRAM PATTERN SKIPPED: allocation failed / PSRAM unavailable\n");}
    else {
    unsigned errors=0;
    for(unsigned pass=0;pass<2;pass++) {
        for(size_t i=0;i<n;i++)p[i]=(uint32_t)i^(pass?0x55555555u:0xaaaaaaaau);
        for(size_t i=0;i<n;i++)if(p[i]!=((uint32_t)i^(pass?0x55555555u:0xaaaaaaaau)))errors++;
    }
    free((void*)p);printf("PSRAM PATTERN 65536 bytes %s errors=%u (partial test)\n",errors?"FAIL":"PASS",errors);
    }
    uint8_t a[256],b[256];esp_err_t x=esp_flash_read(NULL,a,0,sizeof(a)),y=esp_flash_read(NULL,b,0,sizeof(b));
    printf("FLASH READ REPEAT %s (256 bytes at 0; non-destructive, NOT full flash test)\n",x==ESP_OK&&y==ESP_OK&&!memcmp(a,b,sizeof(a))?"PASS":"FAIL");
}

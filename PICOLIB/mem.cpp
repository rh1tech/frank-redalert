// Modified for frank-redalert (RP2350 port), 2026. Changes are marked "frank-ra:".
#include <malloc.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "memflag.h"

#include "psram.h"

void (*Memory_Error)(void) = NULL;
void (*Memory_Error_Exit)(char *string) = NULL;

#ifdef FRANK_RA_BOARD
// frank-ra: the FRANK boards' heap (FRANK/platform/dx_malloc.c) is in PSRAM
// already: these are malloc and free
void PSRAM_Alloc_Init() {}
void *PSRAM_Alloc(size_t size) { return malloc(size); }
#else
extern uint8_t __PsramHeapStart;
extern uint8_t __PsramHeapEnd;

void PSRAM_Alloc_Init()
{
    uint32_t* ptr = (uint32_t*)&__PsramHeapStart;
    *ptr = &__PsramHeapEnd - &__PsramHeapStart;
}

void *PSRAM_Alloc(size_t size)
{
    // very dumb allocator
    printf("psalloc %u\n", size);

    auto ptr = &__PsramHeapStart;
    auto end = &__PsramHeapEnd;

    while(ptr < end)
    {
        uint32_t head = *(uint32_t *)ptr;

        // allocated block
        if(head & (1 << 31))
        {
            ptr += (head & 0xFFFFFF);
            continue;
        }

        printf("\tfree %u at %x\n", head, ptr - &__PsramHeapStart);

        size += 4; // header
        size = (size + 3) & ~3; // align

        *(uint32_t *)ptr = (1 << 31) | size;

        *(uint32_t *)(ptr + size) = head - size;

        return ptr + 4;
    }

    return NULL;
}
#endif // frank-ra

void Force_VM_Page_In(void *buffer, int length)
{
}

void *Alloc(unsigned long bytes_to_alloc, MemoryFlagType flags)
{
	void *ptr;
    
    if(flags & MEM_FIXED_HEAP)
        ptr = PSRAM_Alloc(bytes_to_alloc);
    else
        ptr = new char[bytes_to_alloc];

	if(!ptr && Memory_Error)
		Memory_Error();

	if(ptr && (flags & MEM_CLEAR))
		memset(ptr, 0, bytes_to_alloc);

	return ptr;
}

void Free(void const *pointer)
{
    if(pointer)
        delete[] (char *)pointer;
}

void Mem_Copy(void const *source, void *dest, unsigned long bytes_to_copy)
{
    memcpy(dest, source, bytes_to_copy);
}

void *Resize_Alloc(void *original_ptr, unsigned long new_size_in_bytes)
{
    // it's a good thing that this isn't getting used, because it's wrong!
    void *ptr = realloc(original_ptr, new_size_in_bytes);

    if(!ptr && Memory_Error)
		Memory_Error();

    return ptr;
}

#ifdef FRANK_RA_BOARD
extern "C" size_t dx_heap_psram_free(void); // frank-ra
#endif

long Ram_Free(MemoryFlagType flag)
{
    // used by WSA to decide allocation size
#ifdef FRANK_RA_BOARD
    // frank-ra: the PSRAM heap's (FRANK/platform/dx_malloc.c); newlib's
    // mallinfo would pull in its own allocator
    return (long)dx_heap_psram_free();
#endif
    
    extern char __StackLimit; 
    extern char end;

    // to match _sbrk
    uint32_t heap_size = &__StackLimit - &end;

    return heap_size - mallinfo().uordblks;
}
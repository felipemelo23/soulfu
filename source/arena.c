//    SoulFu - 3D Rogue-like dungeon crawler
//    Copyright (C) 2007 Aaron Bishop
//
//    This program is free software: you can redistribute it and/or modify
//    it under the terms of the GNU General Public License as published by
//    the Free Software Foundation, either version 3 of the License, or
//    (at your option) any later version.
//
//    This program is distributed in the hope that it will be useful,
//    but WITHOUT ANY WARRANTY; without even the implied warranty of
//    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//    GNU General Public License for more details.
//
//    You should have received a copy of the GNU General Public License
//    along with this program.  If not, see <http://www.gnu.org/licenses/>.

//-----------------------------------------------------------------------------------------------
// 64-bit support
//
// The original game stores memory addresses in 32-bit integers (in the index of the datafile,
// inside compiled scripts, on the script stack, ...) and scripts even do arithmetic on them
// (base address + byte offset).  To keep that working on 64-bit platforms, every block of memory
// the game allocates for itself comes from one contiguous arena, and a pointer is stored as its
// 32-bit offset from the start of the arena.  Offsets are linear, so arithmetic keeps working.
//
//  **  sf_malloc / sf_calloc / sf_free - Allocate from the arena
//  **  ptr_to_u32                      - Pointer to 32-bit value (stored in files, scripts, ...)
//  **  u32_to_ptr                      - 32-bit value back to a pointer
//
// Pointers that do not live in the arena (static buffers, string literals...) are given a
// 16KB wide window in the top part of the 32-bit range, so that small offsets still work.
//-----------------------------------------------------------------------------------------------

#include <sys/mman.h>

#define ARENA_SIZE          ((size_t) 2048 * 1024 * 1024)   // Virtual size (pages are committed on use)
#define ARENA_RESERVED      0x1000                          // Small values are never real addresses
#define ARENA_HEADER        16
#define ARENA_ALIGN         16
#define FOREIGN_BASE        0xF0000000u
#define FOREIGN_STRIDE      0x4000u
#define FOREIGN_MAX         ((0xFFFFFFFFu - FOREIGN_BASE) / FOREIGN_STRIDE)

static unsigned char* arena_base = NULL;
static size_t arena_top = ARENA_RESERVED;       // Everything above this has never been used
static size_t arena_free_list = 0;              // Offset of the first free block (address ordered)

static unsigned char* foreign_table[FOREIGN_MAX];
static unsigned int foreign_count = 0;

// Header of every block (size includes the header).  Free blocks keep the offset of the next
// free block in the first 8 bytes of their body.
#define ARENA_HDR_SIZE(b)   (*((size_t*) (b)))
#define ARENA_HDR_USED(b)   (*((size_t*) ((b)+8)))
#define ARENA_NEXT(b)       (*((size_t*) ((b)+ARENA_HEADER)))
#define ARENA_USED_MAGIC    0x5F5F5546u

static void arena_init(void)
{
    if(arena_base == NULL)
    {
        void* m = mmap(NULL, ARENA_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if(m == MAP_FAILED)
        {
            fprintf(stderr, "FATAL: cannot reserve the memory arena\n");
            exit(1);
        }
        arena_base = (unsigned char*) m;
    }
}

//-----------------------------------------------------------------------------------------------
void* sf_malloc(size_t size)
{
    size_t need, off, prev, rest;
    unsigned char* b;

    arena_init();
    need = (size + ARENA_HEADER + ARENA_ALIGN - 1) & ~((size_t) ARENA_ALIGN - 1);
    if(need < 2*ARENA_HEADER) need = 2*ARENA_HEADER;

    // First fit in the free list...
    prev = 0;
    off = arena_free_list;
    while(off)
    {
        b = arena_base + off;
        if(ARENA_HDR_SIZE(b) >= need)
        {
            size_t next = ARENA_NEXT(b);
            rest = ARENA_HDR_SIZE(b) - need;
            if(rest >= 2*ARENA_HEADER)
            {
                // Split, the remainder takes the place of this block in the list...
                unsigned char* r = b + need;
                ARENA_HDR_SIZE(r) = rest;
                ARENA_HDR_USED(r) = 0;
                ARENA_NEXT(r) = next;
                ARENA_HDR_SIZE(b) = need;
                next = off + need;
            }
            if(prev) ARENA_NEXT(arena_base + prev) = next;
            else arena_free_list = next;
            ARENA_HDR_USED(b) = ARENA_USED_MAGIC;
            return b + ARENA_HEADER;
        }
        prev = off;
        off = ARENA_NEXT(b);
    }

    // Nothing suitable, take it from the top...
    if(arena_top + need >= FOREIGN_BASE || arena_top + need >= ARENA_SIZE)
    {
        fprintf(stderr, "FATAL: out of arena memory\n");
        return NULL;
    }
    b = arena_base + arena_top;
    ARENA_HDR_SIZE(b) = need;
    ARENA_HDR_USED(b) = ARENA_USED_MAGIC;
    arena_top += need;
    return b + ARENA_HEADER;
}

//-----------------------------------------------------------------------------------------------
void* sf_calloc(size_t count, size_t size)
{
    void* p = sf_malloc(count * size);
    if(p) memset(p, 0, count * size);
    return p;
}

//-----------------------------------------------------------------------------------------------
void sf_free(void* ptr)
{
    unsigned char *b, *n, *p;
    size_t off, prev, cur;

    if(ptr == NULL) return;
    b = ((unsigned char*) ptr) - ARENA_HEADER;
    if(ARENA_HDR_USED(b) != ARENA_USED_MAGIC) return;   // Not ours, or freed twice
    ARENA_HDR_USED(b) = 0;
    off = (size_t) (b - arena_base);

    // Find the place in the address ordered list...
    prev = 0;
    cur = arena_free_list;
    while(cur && cur < off)
    {
        prev = cur;
        cur = ARENA_NEXT(arena_base + cur);
    }
    ARENA_NEXT(b) = cur;
    if(prev) ARENA_NEXT(arena_base + prev) = off;
    else arena_free_list = off;

    // Merge with the next block...
    if(cur && off + ARENA_HDR_SIZE(b) == cur)
    {
        n = arena_base + cur;
        ARENA_HDR_SIZE(b) += ARENA_HDR_SIZE(n);
        ARENA_NEXT(b) = ARENA_NEXT(n);
    }
    // ...and with the previous one
    if(prev)
    {
        p = arena_base + prev;
        if(prev + ARENA_HDR_SIZE(p) == off)
        {
            ARENA_HDR_SIZE(p) += ARENA_HDR_SIZE(b);
            ARENA_NEXT(p) = ARENA_NEXT(b);
        }
    }
}

//-----------------------------------------------------------------------------------------------
unsigned int ptr_to_u32(const void* ptr)
{
    // <ZZ> Converts a pointer into the 32-bit value that is stored in the game's data...
    uintptr_t p = (uintptr_t) ptr;
    unsigned int i;

    if(p < ARENA_RESERVED) return (unsigned int) p;             // NULL and small sentinel values
    if(arena_base != NULL && p >= (uintptr_t) arena_base && p < (uintptr_t) arena_base + ARENA_SIZE)
    {
        return (unsigned int) (p - (uintptr_t) arena_base);
    }

    // Not in the arena...  Find or create a window for it...
    for(i = 0; i < foreign_count; i++)
    {
        if(p >= (uintptr_t) foreign_table[i] && p - (uintptr_t) foreign_table[i] < FOREIGN_STRIDE)
        {
            return FOREIGN_BASE + i*FOREIGN_STRIDE + (unsigned int) (p - (uintptr_t) foreign_table[i]);
        }
    }
    if(foreign_count >= FOREIGN_MAX)
    {
        fprintf(stderr, "FATAL: too many foreign pointers\n");
        exit(1);
    }
    foreign_table[foreign_count] = (unsigned char*) p;
    foreign_count++;
    return FOREIGN_BASE + (foreign_count-1)*FOREIGN_STRIDE;
}

//-----------------------------------------------------------------------------------------------
void* u32_to_ptr(unsigned int value)
{
    if(value < ARENA_RESERVED) return (void*) (uintptr_t) value;
    if(value >= FOREIGN_BASE)
    {
        unsigned int i = (value - FOREIGN_BASE) / FOREIGN_STRIDE;
        if(i < foreign_count) return foreign_table[i] + ((value - FOREIGN_BASE) % FOREIGN_STRIDE);
        return NULL;
    }
    return arena_base + value;
}

#define u32p(v) ((unsigned char*) u32_to_ptr(v))
// Shortcuts...
#define sdf_read_ptr(location)          ((unsigned char*) u32_to_ptr(sdf_read_unsigned_int((unsigned char*) (location))))
#define sdf_write_ptr(location, ptr)    sdf_write_unsigned_int((unsigned char*) (location), ptr_to_u32(ptr))
#define malloc(x)                       sf_malloc(x)
#define calloc(x, y)                    sf_calloc(x, y)
#define free(x)                         sf_free(x)

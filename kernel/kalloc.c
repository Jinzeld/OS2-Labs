// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"

void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

struct {
  struct spinlock lock;
  struct run *freelist;
} kmem;

struct {
  struct spinlock lock;
  char *start;  // Start of superpage region
  char *end;    // End of superpage region
  uint64 bitmap;  // Bitmap for tracking allocated superpages (1 bit per superpage)
} superpage_allocator;

// Initialize the superpage allocator
void superpage_init(void) {
  initlock(&superpage_allocator.lock, "superpage");
  superpage_allocator.bitmap = 0;
  superpage_allocator.start = 0;
  superpage_allocator.end = 0;
}

// Allocate a 2MB-aligned superpage
void* superalloc(void) {
  acquire(&superpage_allocator.lock);
  
  // Find a free superpage in the bitmap
  for(int i = 0; i < NUM_SUPERPAGES; i++) {
    if((superpage_allocator.bitmap & (1UL << i)) == 0) {
      // Mark as allocated
      superpage_allocator.bitmap |= (1UL << i);
      void *pa = (void*)((uint64)superpage_allocator.start + i * SUPERPAGE_SIZE);
      
      release(&superpage_allocator.lock);
      
      memset(pa, 0, SUPERPAGE_SIZE);
      return pa;
    }
  }
  
  release(&superpage_allocator.lock);
  return 0;  // No free superpages
}

// Free a superpage
void superfree(void *pa) {
  if(pa == 0)
    return;
    
  acquire(&superpage_allocator.lock);
  
  // Calculate which superpage this is
  uint64 offset = (char*)pa - superpage_allocator.start;
  int index = offset / SUPERPAGE_SIZE;
  
  if(index >= 0 && index < NUM_SUPERPAGES) {
    // Mark as free
    superpage_allocator.bitmap &= ~(1UL << index);
  }
  
  release(&superpage_allocator.lock);
}

void kinit()
{
  initlock(&kmem.lock, "kmem");
  superpage_init();
  
  // Calculate 2MB-aligned start for superpages
  uint64 superpage_start_addr = PGROUNDUP((uint64)end);
  
  // Align to 2MB boundary
  if(superpage_start_addr % SUPERPAGE_SIZE != 0) {
    superpage_start_addr = ((superpage_start_addr / SUPERPAGE_SIZE) + 1) * SUPERPAGE_SIZE;
  }
  
  char *superpage_end = (char*)superpage_start_addr + NUM_SUPERPAGES * SUPERPAGE_SIZE;
  superpage_allocator.start = (char*)superpage_start_addr;
  superpage_allocator.end = superpage_end;
  
  // Rest of physical memory goes to regular allocator
  freerange(superpage_end, (void*)PHYSTOP);
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE)
    kfree(p);
}

// Free the page of physical memory pointed at by pa,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  struct run *r;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;

  acquire(&kmem.lock);
  r->next = kmem.freelist;
  kmem.freelist = r;
  release(&kmem.lock);
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
void *
kalloc(void)
{
  struct run *r;

  acquire(&kmem.lock);
  r = kmem.freelist;
  if(r)
    kmem.freelist = r->next;
  release(&kmem.lock);

  if(r)
    memset((char*)r, 5, PGSIZE); // fill with junk
  return (void*)r;
}

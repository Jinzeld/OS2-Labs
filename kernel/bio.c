// Buffer cache.
//
// The buffer cache is a linked list of buf structures holding
// cached copies of disk block contents.  Caching disk blocks
// in memory reduces the number of disk reads and also provides
// a synchronization point for disk blocks used by multiple processes.
//
// Interface:
// * To get a buffer for a particular disk block, call bread.
// * After changing buffer data, call bwrite to write it to disk.
// * When done with the buffer, call brelse.
// * Do not use the buffer after calling brelse.
// * Only one process at a time can use a buffer,
//     so do not keep them longer than necessary.

#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "riscv.h"
#include "defs.h"
#include "fs.h"
#include "buf.h"

#define NBUCKET 13  // Prime number for better hash distribution

struct {
  struct spinlock lock;
  struct buf buf[NBUF];
  
  // Hash table of buffers
  struct spinlock bucket_locks[NBUCKET];
  struct buf *bucket[NBUCKET];
} bcache;

int
hash(uint blockno)
{
  return blockno % NBUCKET;
}

void
binit(void)
{
  struct buf *b;

  initlock(&bcache.lock, "bcache");
  
  // Initialize bucket locks
  for(int i = 0; i < NBUCKET; i++) {
    initlock(&bcache.bucket_locks[i], "bcache.bucket");
  }

  // Initialize all buffers and add them to bucket 0
  for(b = bcache.buf; b < bcache.buf+NBUF; b++){
    initsleeplock(&b->lock, "buffer");
    b->refcnt = 0;
    b->next = bcache.bucket[0];
    bcache.bucket[0] = b;
  }
}

// Look through buffer cache for block on device dev/
// If not found, allocate a buffer
// In either case, return locked buffer
static struct buf*
bget(uint dev, uint blockno)
{
  struct buf *b;
  int idx = hash(blockno);

  acquire(&bcache.bucket_locks[idx]);

  // Is the block already cached?
  for(b = bcache.bucket[idx]; b; b = b->next){
    if(b->dev == dev && b->blockno == blockno){
      b->refcnt++;
      release(&bcache.bucket_locks[idx]);
      acquiresleep(&b->lock);
      return b;
    }
  }

  // Not cached. 
  release(&bcache.bucket_locks[idx]);
  
  acquire(&bcache.lock);
  
  // Check again if block is now cached (race condition)
  acquire(&bcache.bucket_locks[idx]);
  for(b = bcache.bucket[idx]; b; b = b->next){
    if(b->dev == dev && b->blockno == blockno){
      b->refcnt++;
      release(&bcache.bucket_locks[idx]);
      release(&bcache.lock);
      acquiresleep(&b->lock);
      return b;
    }
  }
  release(&bcache.bucket_locks[idx]);
  
  // Find an unused buffer
  struct buf *victim = 0;
  int victim_idx = -1;
  
  for(int i = 0; i < NBUCKET; i++) {
    acquire(&bcache.bucket_locks[i]);
    for(b = bcache.bucket[i]; b; b = b->next) {
      if(b->refcnt == 0) {
        victim = b;
        victim_idx = i;
        break;
      }
    }
    
    if(victim) {
      // Found a victim - remove from old bucket
      struct buf **prev = &bcache.bucket[victim_idx];
      while(*prev != victim) {
        prev = &(*prev)->next;
      }
      *prev = victim->next;
      
      // Set up the victim buffer
      victim->dev = dev;
      victim->blockno = blockno;
      victim->valid = 0;
      victim->refcnt = 1;
      
      release(&bcache.bucket_locks[victim_idx]);
      
      // Add to new bucket
      acquire(&bcache.bucket_locks[idx]);
      victim->next = bcache.bucket[idx];
      bcache.bucket[idx] = victim;
      release(&bcache.bucket_locks[idx]);
      
      release(&bcache.lock);
      acquiresleep(&victim->lock);
      return victim;
    }
    
    release(&bcache.bucket_locks[i]);
  }
  
  release(&bcache.lock);
  panic("bget: no buffers");
}

// Return a locked buf with the contents of the indicated block.
struct buf*
bread(uint dev, uint blockno)
{
  struct buf *b;

  b = bget(dev, blockno);
  if(!b->valid) {
    virtio_disk_rw(b, 0);
    b->valid = 1;
  }
  return b;
}

// Write b's contents to disk.  Must be locked.
void
bwrite(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("bwrite");
  virtio_disk_rw(b, 1);
}

// Release a locked buffer.
void
brelse(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("brelse");

  releasesleep(&b->lock);

  int idx = hash(b->blockno);
  acquire(&bcache.bucket_locks[idx]);
  b->refcnt--;
  release(&bcache.bucket_locks[idx]);
}

void
bpin(struct buf *b) {
  int idx = hash(b->blockno);
  acquire(&bcache.bucket_locks[idx]);
  b->refcnt++;
  release(&bcache.bucket_locks[idx]);
}

void
bunpin(struct buf *b) {
  int idx = hash(b->blockno);
  acquire(&bcache.bucket_locks[idx]);
  b->refcnt--;
  release(&bcache.bucket_locks[idx]);
}
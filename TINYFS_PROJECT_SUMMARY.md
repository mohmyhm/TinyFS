# TinyFS - File System Implementation

## Project Objective
Implement a simple Unix-like file system called **TinyFS** with core filesystem operations including file metadata inspection, file deletion, size retrieval, and file reading. The filesystem operates on an 8MB virtual disk with 2048 blocks of 4KB each, supporting 512 inodes with direct and indirect block pointers.

**Project Status:** ✅ **WORKING** - All core operations functional (debug, delete, getsize, read, cat, copyout)

---

## File System Specifications

### Disk Layout
- **Total Size:** 8 MB (8,388,608 bytes)
- **Block Size:** 4 KB (4,096 bytes)
- **Total Blocks:** 2,048
- **Magic Number:** `0xc3450545` (TFS_MAGIC)

### Inode Configuration
- **Total Inodes:** 512
- **Inodes per Block:** 128 (4096 / 32 bytes)
- **Inode Blocks:** 4 blocks (blocks 1-4)
- **Direct Pointers:** 5 per inode
- **Indirect Pointer:** 1 per inode (pointing to block with 1024 pointers)
- **Max File Size:** ~4 MB ((5 + 1024) × 4KB)

### Block Layout Structure
```
Block 0:    Superblock (metadata, bitmaps)
Blocks 1-4: Inode blocks (128 inodes per block = 512 total)
Block 5+:   Root directory + Data blocks
```

---

## Critical Files & Implementation

### 1. **`fs.h`** - File System Interface
**Location:** `/CIS545/TinyFS/fs.h`

**Function Declarations:**
```c
void tfs_debug();                              // Display filesystem metadata
int  tfs_format();                             // Initialize filesystem
int  tfs_mount();                              // Mount filesystem
int  tfs_create(const char *);                 // Create new file
int  tfs_delete(const char *);                 // Delete file
int  tfs_getsize(const char *);                // Get file size
int  tfs_get_inumber(const char *);            // Get inode number from filename
int  tfs_read(int inumber, char *data, int length, int offset);  // Read file
int  tfs_write(int inumber, const char *data, int length, int offset); // Write file
```

---

### 2. **`fs.c`** - Core File System Implementation
**Location:** `/CIS545/TinyFS/fs.c`

#### **Key Data Structures**

**A. Superblock Structure**
```c
struct tfs_superblock {
    int signature;                                    // Magic number (0xc3450545)
    int num_blocks;                                   // Total blocks (2048)
    int num_inodes;                                   // Total inodes (512)
    int root_inode;                                   // Root directory inode (1)
    unsigned int block_in_use[NUM_BLOCKS/32];        // Block allocation bitmap
    unsigned int inode_in_use[NUM_INODES/32];        // Inode allocation bitmap
};
```

**B. Inode Structure**
```c
struct tfs_inode {
    int type;                    // File type: REGULAR (1) or DIR (2)
    int size;                    // File size in bytes
    int direct[5];               // 5 direct block pointers
    int indirect;                // 1 indirect block pointer
};
```

**C. Directory Entry Structure**
```c
struct tfs_dir_entry {
    int valid;                   // Entry validity flag
    char fname[24];              // Filename (23 chars + null terminator)
    int inum;                    // Inode number
};
```

**D. Unified Block Union**
```c
union tfs_block {
    struct tfs_superblock super;                    // Superblock view
    struct tfs_inode inode[128];                    // Inode block view
    struct tfs_dir_entry dentry[128];               // Directory block view
    int pointers[1024];                             // Indirect block view
    char data[4096];                                // Raw data view
};
```

---

### 3. **`tfs_debug()` Function** - File System Inspector

**Purpose:** Display comprehensive filesystem metadata including block usage, inode usage, and detailed file information.

**Implementation Highlights:**

**A. Variable Initialization**
```c
int i, j;                    // Loop counters
int b_in_use = 0;            // Blocks in use counter
int inodes_in_use = 1;       // Start at 1 (root inode always in use)
int curr_inode = 0;          // Global tracker for current inode number
union tfs_block block, dir_block;  // Block buffers
```

**B. Superblock Validation**
```c
disk_read(0, block.data);  // Read superblock from block 0

// Validate magic number
if (block.super.signature == TFS_MAGIC)
    printf("      signature is valid\n");
```

**C. Count Blocks in Use**
```c
for (i = 0; i < NUM_BLOCKS; i++)
    if (block.super.block_in_use[i / BITS_PER_UINT] & (1 << (i % BITS_PER_UINT)))
        b_in_use++;
printf("      %d blocks in use\n", b_in_use);
```

**D. Count Inodes in Use**
```c
for (i = 1; i <= NUM_INODE_BLOCKS; i++) {
    disk_read(i, block.data);
    for (j = 0; j < INODES_PER_BLOCK; j++) {
        if (block.inode[j].type != 0) {
            inodes_in_use++;
        }
    }
}
printf("      %d inodes in use\n", inodes_in_use);
```

**E. Display File Details**
```c
for (i = 1; i <= NUM_INODE_BLOCKS; i++) {
    disk_read(i, block.data);
    for (j = 0; j < INODES_PER_BLOCK; j++) {
        if (block.inode[j].type != 0 && block.inode[j].size > 0) {
            // Default to "root" for inode 1, "unknown" for others
            char *filename = (curr_inode == 1) ? "root" : "unknown";
            
            // Search directory for filename
            disk_read(NUM_INODE_BLOCKS + 1, dir_block.data);  // Read root dir (block 5)
            for (int k = 0; k < NUM_DENTRIES_PER_BLOCK; k++) {
                if (dir_block.dentry[k].valid && dir_block.dentry[k].inum == curr_inode) {
                    filename = dir_block.dentry[k].fname;
                    break;
                }
            }
            
            // Print file info
            printf("%s inode %d:\n      size: %d bytes\n      direct blocks:", 
                   filename, curr_inode, block.inode[j].size);
            
            // Display direct block pointers
            for (int k = 0; k < POINTERS_PER_INODE; k++) {
                if (block.inode[j].direct[k] != 0) {
                    printf(" %d", block.inode[j].direct[k]);
                }
            }
            
            // Display indirect block pointers
            if (block.inode[j].indirect != 0) {
                printf("\n      indirect block: %d\n      indirect data blocks:", 
                       block.inode[j].indirect);
                union tfs_block indirect_block;
                disk_read(block.inode[j].indirect, indirect_block.data);
                for (int k = 0; k < POINTERS_PER_BLOCK; k++) {
                    if (indirect_block.pointers[k] != 0) {
                        printf(" %d", indirect_block.pointers[k]);
                    }
                }
            }
            printf("\n");
            curr_inode++;
        } else {
            curr_inode++;  // Increment even for empty inodes
        }
    }
}
```

**Key Design Decisions:**
1. **Root Inode Always Valid:** `inodes_in_use` starts at 1 (inode 1 reserved for root directory)
2. **Global Inode Tracking:** `curr_inode` tracks current inode number across all blocks
3. **Filename Resolution:** Searches root directory (block 5) to match inode numbers with filenames
4. **Root Directory Location:** Block 5 calculated as: 1 superblock + 4 inode blocks = block 5

---

### 4. **`tfs_delete()` Function** - File Deletion

**Purpose:** Delete a file by clearing its data blocks, indirect blocks, and inode bitmap entry.

**Implementation:**

```c
int tfs_delete(const char *filename) {
    // Step 1: Get inode number
    int inum = tfs_get_inumber(filename);
    if (inum == 0) {
        return 0;  // File not found
    }
    
    // Step 2: Calculate inode location
    int inode_block_num = inum / INODES_PER_BLOCK + 1;  // +1 for superblock
    int inode_index = inum % INODES_PER_BLOCK;
    
    // Step 3: Read inode block
    union tfs_block inode_block;
    disk_read(inode_block_num, inode_block.data);
    struct tfs_inode *inode = &inode_block.inode[inode_index];
    
    // Step 4: Read superblock
    union tfs_block superblock;
    disk_read(0, superblock.data);
    
    // Step 5: Release direct blocks
    for (int i = 0; i < POINTERS_PER_INODE; i++) {
        if (inode->direct[i] != 0) {
            // Clear bit in block bitmap
            superblock.super.block_in_use[inode->direct[i] / BITS_PER_UINT] 
                &= ~(1 << (inode->direct[i] % BITS_PER_UINT));
            inode->direct[i] = 0;
        }
    }
    
    // Step 6: Release indirect block and its data blocks
    if (inode->indirect != 0) {
        union tfs_block indirect_block;
        disk_read(inode->indirect, indirect_block.data);
        
        // Free all blocks pointed to by indirect block
        for (int i = 0; i < POINTERS_PER_BLOCK; i++) {
            if (indirect_block.pointers[i] != 0) {
                superblock.super.block_in_use[indirect_block.pointers[i] / BITS_PER_UINT] 
                    &= ~(1 << (indirect_block.pointers[i] % BITS_PER_UINT));
            }
        }
        
        // Free the indirect block itself
        superblock.super.block_in_use[inode->indirect / BITS_PER_UINT] 
            &= ~(1 << (inode->indirect % BITS_PER_UINT));
        inode->indirect = 0;
    }
    
    // Step 7: Clear inode bitmap
    superblock.super.inode_in_use[inum / BITS_PER_UINT] 
        &= ~(1 << (inum % BITS_PER_UINT));
    
    // Step 8: Write back to disk
    disk_write(0, superblock.data);
    disk_write(inode_block_num, inode_block.data);
    
    return inum;
}
```

**Algorithm Flow:**
1. Get inode number from filename
2. Calculate which block contains the inode and its index within that block
3. Read inode block from disk
4. Clear all direct block pointers in superblock bitmap
5. If indirect block exists, clear all pointers within it, then clear the indirect block itself
6. Clear inode bitmap entry
7. Write modified superblock and inode block back to disk

---

### 5. **`tfs_get_inumber()` Function** - Filename to Inode Translation

**Purpose:** Retrieve the inode number associated with a given filename by searching the root directory.

**Implementation:**

```c
int tfs_get_inumber(const char *filename) {
    union tfs_block block;
    
    // Root directory is at block 5
    // Calculation: 1 (superblock) + 4 (inode blocks) = block 5
    disk_read(5, block.data);
    
    // Search all directory entries
    for (int i = 0; i < NUM_DENTRIES_PER_BLOCK; i++) {
        if (block.dentry[i].valid && 
            strcmp(block.dentry[i].fname, filename) == 0) {
            return block.dentry[i].inum;
        }
    }
    
    return 0;  // File not found
}
```

**Root Directory Block Calculation:**
- **Block 0:** Superblock
- **Blocks 1-4:** Inode blocks (512 inodes ÷ 128 inodes/block = 4 blocks)
- **Block 5:** Root directory starts here

**Logic:**
- Each block can hold: 4096 bytes ÷ 32 bytes/inode = 128 inodes
- Total inode blocks needed: 512 inodes ÷ 128 = 4 blocks
- Root directory begins at: 1 + 4 = block 5

---

### 6. **`tfs_getsize()` Function** - File Size Retrieval

**Purpose:** Return the size (in bytes) of a file.

**Implementation:**

```c
int tfs_getsize(const char *filename) {
    // Step 1: Get inode number
    int inum = tfs_get_inumber(filename);
    if (inum == 0) {
        return -1;  // File not found
    }
    
    // Step 2: Read inode block
    union tfs_block block;
    disk_read(inum / INODES_PER_BLOCK + 1, block.data);
    
    // Step 3: Access specific inode
    struct tfs_inode *inode = &block.inode[inum % INODES_PER_BLOCK];
    
    // Step 4: Return file size
    return inode->size;
}
```

**Key Operations:**
1. Convert filename to inode number using `tfs_get_inumber()`
2. Calculate which block contains the inode: `inum / 128 + 1`
3. Calculate index within block: `inum % 128`
4. Return `inode->size` field

---

### 7. **`tfs_read()` Function** - File Reading

**Purpose:** Read data from a file starting at a specific offset into a buffer.

**Implementation:**

```c
int tfs_read(int inumber, char *data, int length, int offset) {
    // Step 1: Validate inode number
    if (inumber <= 0 || inumber >= NUM_INODES) {
        return 0;
    }
    
    // Step 2: Calculate inode location
    int inode_block_num = inumber / INODES_PER_BLOCK + 1;
    int inode_index = inumber % INODES_PER_BLOCK;
    
    // Step 3: Read inode block
    union tfs_block inode_block;
    disk_read(inode_block_num, inode_block.data);
    struct tfs_inode *inode = &inode_block.inode[inode_index];
    
    // Step 4: Check if offset is beyond file end
    if (offset >= inode->size) {
        return 0;  // Nothing to read
    }
    
    // Step 5: Calculate actual bytes to read
    int bytes_to_read = MIN(length, inode->size - offset);
    int bytes_read = 0;
    
    // Step 6: Read data from direct blocks
    while (bytes_to_read > 0 && bytes_read < length) {
        // Calculate which block contains the data
        int block_num = inode->direct[(offset + bytes_read) / DISK_BLOCK_SIZE];
        
        // Calculate offset within the block
        int block_offset = (offset + bytes_read) % DISK_BLOCK_SIZE;
        
        // Calculate how much to read from this block
        int size_to_read = MIN(DISK_BLOCK_SIZE - block_offset, bytes_to_read);
        
        // Read the block
        union tfs_block data_block;
        disk_read(block_num, data_block.data);
        
        // Copy data to buffer
        memcpy(data + bytes_read, data_block.data + block_offset, size_to_read);
        
        // Update counters
        bytes_read += size_to_read;
        bytes_to_read -= size_to_read;
    }
    
    return bytes_read;
}
```

**Helper Macro:**
```c
#define MIN(a, b) ((a) < (b) ? (a) : (b))
```

**Algorithm Flow:**
1. **Validation:** Check if inode number is valid (0 < inumber < 512)
2. **Locate Inode:** Calculate block number and index within block
3. **Boundary Check:** Ensure offset doesn't exceed file size
4. **Calculate Read Amount:** Read at most `length` bytes or to end of file
5. **Block-by-Block Reading:**
   - Determine which direct block contains data at current offset
   - Calculate offset within that block
   - Determine how many bytes to read from this block (min of: remaining space in block, remaining bytes to read)
   - Read block from disk
   - Copy relevant portion to output buffer
   - Update counters and repeat

**Example:**
```
File size: 10,000 bytes
Offset: 3,000
Length: 8,000
Actual read: 7,000 bytes (10,000 - 3,000 = 7,000)

Block 0 (bytes 0-4095):     Skip (offset starts at 3000)
Block 0 (bytes 3000-4095):  Read 1,096 bytes
Block 1 (bytes 4096-8191):  Read 4,096 bytes
Block 2 (bytes 8192-9999):  Read 1,808 bytes
Total: 7,000 bytes
```

---

### 8. **`disk.h`** - Disk Interface
**Location:** `/CIS545/TinyFS/disk.h`

**API Functions:**
```c
#define DISK_BLOCK_SIZE 4096

int  disk_init(const char *filename, int nblocks);  // Initialize virtual disk
void disk_read(int blocknum, char *data);            // Read block from disk
void disk_write(int blocknum, const char *data);     // Write block to disk
void disk_close();                                   // Close disk file
```

---

### 9. **`shell.c`** - Interactive Shell Interface
**Location:** `/CIS545/TinyFS/shell.c`

**Supported Commands:**
```bash
debug               # Display filesystem metadata
delete <filename>   # Delete a file
getsize <filename>  # Show file size
cat <filename>      # Display file contents
copyout <tfs_file> <output_file>  # Copy file from TinyFS to host filesystem
help                # Show command list
quit/exit           # Exit shell
```

**Usage:**
```bash
./tinyfs image1
TinyFS> debug
TinyFS> getsize myfile.txt
TinyFS> cat myfile.txt
TinyFS> delete myfile.txt
TinyFS> quit
```

---

## Debugging Experience & Bug Fixes

### Bug #1: Incorrect Inode Count (Off-by-One Error)
**Problem:** `inodes_in_use` was initialized to 0, resulting in count being one less than actual

**Cause:** Root inode (inode 1) is always in use but wasn't being counted

**Fix:** Initialize `inodes_in_use = 1` to account for root inode
```c
int inodes_in_use = 1;  // Start at 1 for root inode
```

---

### Bug #2: Incorrect Filename Display
**Problem:** Couldn't retrieve actual filenames, all showed as "unknown"

**Initial Approach (Failed):**
```c
int curr_inode = (i - 1) * INODES_PER_BLOCK + j;  // Formula-based calculation
```

**Issue:** Formula was complex and error-prone across block boundaries

**Solution:** Use global counter variable `curr_inode` incremented for every inode
```c
int curr_inode = 0;  // Initialize once at start

// In nested loop:
if (block.inode[j].type != 0 && block.inode[j].size > 0) {
    // Process inode
    curr_inode++;
} else {
    curr_inode++;  // Increment even for empty inodes
}
```

---

### Bug #3: Missing Inode Number Validation in Directory Search
**Problem:** Directory search wasn't checking if inode number matched `curr_inode`

**Fix:** Added validation in directory entry search
```c
for (int k = 0; k < NUM_DENTRIES_PER_BLOCK; k++) {
    if (dir_block.dentry[k].valid && 
        dir_block.dentry[k].inum == curr_inode) {  // ← Added this check
        filename = dir_block.dentry[k].fname;
        break;
    }
}
```

---

### Bug #4: Root Directory Block Miscalculation
**Problem:** Incorrect block number for root directory

**Solution:** Properly calculated root directory location:
- 1 superblock + 4 inode blocks = **block 5**

```c
disk_read(5, block.data);  // Root directory at block 5
```

---

## File System Design Diagrams

### Block Allocation Structure
```
┌─────────────┬───────────────────────┬─────────────────────┐
│   Block 0   │   Blocks 1-4          │   Blocks 5-2047     │
│  Superblock │   Inode Blocks        │   Data & Directory  │
│  (Metadata) │   (512 inodes)        │   (Root dir starts  │
│             │   128 inodes/block    │    at block 5)      │
└─────────────┴───────────────────────┴─────────────────────┘
```

### Inode Structure with Pointers
```
Inode Structure:
┌────────────────┐
│ type           │  Regular file (1) or Directory (2)
│ size           │  File size in bytes
│ direct[0]      │ ──→ Data Block (4KB)
│ direct[1]      │ ──→ Data Block (4KB)
│ direct[2]      │ ──→ Data Block (4KB)
│ direct[3]      │ ──→ Data Block (4KB)
│ direct[4]      │ ──→ Data Block (4KB)
│ indirect       │ ──→ Indirect Block (contains 1024 pointers)
└────────────────┘         │
                           ├──→ Data Block (4KB)
                           ├──→ Data Block (4KB)
                           ├──→ ...
                           └──→ Data Block (4KB)

Max File Size: (5 + 1024) × 4KB = 4,116 KB ≈ 4 MB
```

### Bitmap Structure
```
Block Bitmap (tracks 2048 blocks):
Each bit represents one block (1 = in use, 0 = free)
Array size: 2048 / 32 = 64 unsigned ints

Inode Bitmap (tracks 512 inodes):
Each bit represents one inode (1 = in use, 0 = free)
Array size: 512 / 32 = 16 unsigned ints

Bit manipulation:
- Check if block i is in use: 
  block_in_use[i / 32] & (1 << (i % 32))
  
- Set block i as in use:
  block_in_use[i / 32] |= (1 << (i % 32))
  
- Clear block i (mark as free):
  block_in_use[i / 32] &= ~(1 << (i % 32))
```

---

## Test Cases & Verification

### Test Case 1: Debug Command
```bash
TinyFS> debug
superblock:
      signature is valid
      15 blocks in use
      3 inodes in use
root inode 1:
      size: 512 bytes
      direct blocks: 5
file1.txt inode 2:
      size: 8192 bytes
      direct blocks: 6 7
```

### Test Case 2: File Operations
```bash
TinyFS> getsize file1.txt
file file1.txt has size 8192

TinyFS> cat file1.txt
[File contents displayed]

8192 bytes copied

TinyFS> delete file1.txt
file file1.txt inode 2 deleted.

TinyFS> getsize file1.txt
getsize failed!
```

### Test Case 3: Copy Out
```bash
TinyFS> copyout myfile.txt /tmp/output.txt
copied file myfile.txt (inode 3) to file /tmp/output.txt

4096 bytes copied
```

---

## Learning Outcomes

1. **File System Architecture:** Understanding superblocks, inodes, directory entries, and block allocation
2. **Bitmap Management:** Efficient tracking of block and inode allocation using bit manipulation
3. **Indirect Block Pointers:** Implementing two-level addressing for larger files
4. **Block I/O Operations:** Reading and writing fixed-size blocks to/from disk
5. **Memory Management:** Using union types for multiple views of the same block data
6. **Directory Management:** Mapping filenames to inode numbers through directory entries
7. **Data Structure Design:** Calculating offsets, block numbers, and indices efficiently
8. **Debugging File Systems:** Systematic approach to troubleshooting low-level storage issues

---

## Algorithm Complexity

| Operation | Time Complexity | Space Complexity |
|-----------|----------------|------------------|
| **tfs_debug** | O(n + m) where n=blocks, m=inodes | O(1) |
| **tfs_delete** | O(k) where k=indirect pointers | O(1) |
| **tfs_get_inumber** | O(d) where d=directory entries | O(1) |
| **tfs_getsize** | O(1) | O(1) |
| **tfs_read** | O(b) where b=blocks to read | O(1) |

---

## Design Advantages

| Feature | Advantage |
|---------|-----------|
| **Union Block Type** | Single memory structure for multiple block interpretations |
| **Bitmap Allocation** | Fast O(1) block allocation/deallocation checking |
| **Direct Pointers** | Fast access to small files (<20KB) without indirection |
| **Indirect Pointers** | Support for files up to 4MB with only one level of indirection |
| **Fixed Block Size** | Simplifies disk I/O and reduces fragmentation |
| **Simple Directory** | All files in single root directory (easy implementation) |

---

## Future Enhancements
- Multi-level directory support (subdirectories)
- Double/triple indirect pointers for larger files
- File permissions and ownership
- Hard links and symbolic links
- Free block list instead of bitmap (faster allocation)
- Write operation implementation
- File caching for better performance
- Journal/logging for crash recovery

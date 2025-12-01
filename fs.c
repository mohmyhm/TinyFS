
#include "fs.h"
#include "disk.h"

#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <unistd.h>

// for the 8M file system
#define TFS_MAGIC  0xc3450545

#define NUM_BLOCKS 2048
#define NUM_INODES 512 
#define NUM_DENTRIES_PER_BLOCK 128

#define INODES_PER_BLOCK   128
#define POINTERS_PER_INODE 5
#define POINTERS_PER_BLOCK 1024

#define NUM_INODE_BLOCKS (NUM_INODES / INODES_PER_BLOCK) //new change

#define MIN(a, b) ((a) < (b) ? (a) : (b)) // new 



#define BITS_PER_UINT 32

// file type
#define REGULAR 1
#define DIR 2

struct tfs_superblock {
	int signature ; // Signature 
	int num_blocks; // number of blocks; same as NUM_BLOCKS in this project
	int num_inodes; // number of inodes; same as NUM_INODES in this project
	int root_inode; // inode number of root directory ; use 1
	unsigned int block_in_use[NUM_BLOCKS/BITS_PER_UINT];
	unsigned int inode_in_use[NUM_INODES/BITS_PER_UINT];
};

struct tfs_dir_entry {
	int valid; 
	char fname[24];
        int inum;
};

struct tfs_inode {
	int type;
	int size;
	int direct[POINTERS_PER_INODE];
	int indirect;
};

union tfs_block {
	struct tfs_superblock super;
	struct tfs_inode inode[INODES_PER_BLOCK];
	struct tfs_dir_entry dentry[NUM_DENTRIES_PER_BLOCK]; 
	int pointers[POINTERS_PER_BLOCK];
	char data[DISK_BLOCK_SIZE];
};

void tfs_debug() {
    int i, j;
    int b_in_use = 0;
    int inodes_in_use = 1;
    int curr_inode = 0; // a new parameter to track the current inode 

    union tfs_block block, dir_block;

    disk_read(0, block.data);  // reading the superblock
    printf("superblock:\n");
    if (block.super.signature == TFS_MAGIC)
        printf("      signature is valid\n");
    else
        printf("      signature is invalid\n");

    for (i = 0; i < NUM_BLOCKS; i++)
        if (block.super.block_in_use[i / BITS_PER_UINT] & (1 << (i % BITS_PER_UINT)))
            b_in_use++;
    printf("      %d blocks in use \n", b_in_use);

    for (i = 1; i <= NUM_INODE_BLOCKS; i++) {
        disk_read(i, block.data);
        for (j = 0; j < INODES_PER_BLOCK; j++) {
            if (block.inode[j].type != 0) {
                inodes_in_use++;
            }
        }
    }
    printf("      %d inodes in use\n", inodes_in_use);

    for (i = 1; i <= NUM_INODE_BLOCKS; i++) {
        disk_read(i, block.data);
        for (j = 0; j < INODES_PER_BLOCK; j++) {
            if (block.inode[j].type != 0 && block.inode[j].size > 0) { // this is to check if inode is in use and has data
                char *filename = (curr_inode == 1) ? "root" : "unknown";
		disk_read(NUM_INODE_BLOCKS + 1, dir_block.data);
                for (int k = 0; k < NUM_DENTRIES_PER_BLOCK; k++) {
                    if (dir_block.dentry[k].valid && dir_block.dentry[k].inum == curr_inode) {
                        filename = dir_block.dentry[k].fname;
                        break;
                    }
                }

                printf("%s inode %d: \n      size: %d bytes\n      direct blocks:", filename, curr_inode, block.inode[j].size);
                for (int k = 0; k < POINTERS_PER_INODE; k++) {
                    if (block.inode[j].direct[k] != 0) {
                        printf(" %d", block.inode[j].direct[k]);
                    }
                }
                if (block.inode[j].indirect != 0) {
                    printf("\n      indirect block: %d\n      indirect data blocks:", block.inode[j].indirect);
                    union tfs_block indirect_block;
                    disk_read(block.inode[j].indirect, indirect_block.data);
                    for (int k = 0; k < POINTERS_PER_BLOCK; k++) {
                        if (indirect_block.pointers[k] != 0) {
                            printf(" %d", indirect_block.pointers[k]);
                        }
                    }
                }
                printf("\n");

                curr_inode++; // increase the inode number
            } else {
                curr_inode++; // increase the inode number to catch up
            }
        }
    }
}




int tfs_delete(const char *filename) {
    int inum = tfs_get_inumber(filename);
    if (inum == 0) {
        return 0;  // file can not be found
    }

    int inode_block_num = inum / INODES_PER_BLOCK + 1;
    int inode_index = inum % INODES_PER_BLOCK;

    union tfs_block inode_block;
    disk_read(inode_block_num, inode_block.data);
    struct tfs_inode *inode = &inode_block.inode[inode_index];

    union tfs_block superblock;
    disk_read(0, superblock.data);

    // releasing direct blocks
    for (int i = 0; i < POINTERS_PER_INODE; i++) {
        if (inode->direct[i] != 0) {
            superblock.super.block_in_use[inode->direct[i] / BITS_PER_UINT] &= ~(1 << (inode->direct[i] % BITS_PER_UINT));
            inode->direct[i] = 0;
        }
    }

    // releasing indirect block
    if (inode->indirect != 0) {
        union tfs_block indirect_block;
        disk_read(inode->indirect, indirect_block.data);
        for (int i = 0; i < POINTERS_PER_BLOCK; i++) {
            if (indirect_block.pointers[i] != 0) {
                superblock.super.block_in_use[indirect_block.pointers[i] / BITS_PER_UINT] &= ~(1 << (indirect_block.pointers[i] % BITS_PER_UINT));
            }
        }
        superblock.super.block_in_use[inode->indirect / BITS_PER_UINT] &= ~(1 << (inode->indirect % BITS_PER_UINT));
        inode->indirect = 0;
    }

    // clear the inode 
    superblock.super.inode_in_use[inum / BITS_PER_UINT] &= ~(1 << (inum % BITS_PER_UINT));

    // updated superblock and inode 
    disk_write(0, superblock.data);
    disk_write(inode_block_num, inode_block.data);

    return inum; 
}


int tfs_get_inumber(const char *filename) {
    union tfs_block block;
    // root directory is calculated to be block number 5
    disk_read(5, block.data);
    for (int i = 0; i < NUM_DENTRIES_PER_BLOCK; i++) {
        if (block.dentry[i].valid && strcmp(block.dentry[i].fname, filename) == 0) {
            return block.dentry[i].inum;
        }
    }
    return 0;  // file can not be found
}


int tfs_getsize(const char *filename) {
    int inum = tfs_get_inumber(filename);
    if (inum == 0) {
        return -1;  // if File is not found
    }

    union tfs_block block;
    disk_read(inum / INODES_PER_BLOCK + 1, block.data); 
    struct tfs_inode *inode = &block.inode[inum % INODES_PER_BLOCK];

    return inode->size;
}

int tfs_read(int inumber, char *data, int length, int offset) {
    if (inumber <= 0 || inumber >= NUM_INODES) {
        return 0;
    }
    int inode_block_num = inumber / INODES_PER_BLOCK + 1;
    int inode_index = inumber % INODES_PER_BLOCK;
    // read the block that contains the inode
    union tfs_block inode_block;
    disk_read(inode_block_num, inode_block.data);
    struct tfs_inode *inode = &inode_block.inode[inode_index];

    // checking if the starting offset is beyond the end of the file
    if (offset >= inode->size) {
        return 0; 
    }
    // calculate the number of bytes that can be read
    int bytes_to_read = (offset + length > inode->size) ? inode->size - offset : length;

    // initialize the number of bytes read
    int bytes_read = 0;

    // read data from direct blocks
    while (bytes_to_read > 0 && bytes_read < length) {
        int block_num = inode->direct[(offset + bytes_read) / DISK_BLOCK_SIZE];
        int block_offset = (offset + bytes_read) % DISK_BLOCK_SIZE;
        int size_to_read = MIN(DISK_BLOCK_SIZE - block_offset, bytes_to_read);

        union tfs_block data_block;
        disk_read(block_num, data_block.data);

        memcpy(data + bytes_read, data_block.data + block_offset, size_to_read);

        bytes_read += size_to_read;
        bytes_to_read -= size_to_read;
    }

    // return the number of bytes read
    return bytes_read;
}


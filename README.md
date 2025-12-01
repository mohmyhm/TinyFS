# TinyFS

A simple Unix-like file system implementation operating on an 8MB virtual disk.

## Features

- **File Operations**: Create, delete, read, write files
- **Metadata Management**: Inode-based structure with 512 inodes
- **Block Management**: 2048 blocks of 4KB each
- **Direct & Indirect Pointers**: Supports files up to ~4MB
- **Shell Interface**: Interactive commands for filesystem operations

## Specifications

- Total Size: 8 MB
- Block Size: 4 KB
- Total Inodes: 512
- Max File Size: ~4 MB

## Implementation

Core filesystem operations including:
- File creation and deletion
- Size retrieval and metadata inspection
- File reading with offset support
- Virtual disk management with bitmap allocation

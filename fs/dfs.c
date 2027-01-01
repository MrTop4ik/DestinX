#include <fs/dfs.h>

dfs_ctx_t dfs_ctx;

inode_t *dfs_mount_root(){
    uint64_t page = pmm_alloc_page();

    int status = ahci_read(&ahci_regs->ports[0], 8, 8, &page, 1);
    if (status != 0) return NULL;

    superblock_t *sb = (superblock_t *)(page + DIRECT_OFFSET);

    if (sb->magic == DFS_MAGIC) serial_print("[DFS] DFS Magic check success\n");
    else serial_print("[DFS] Wrong Magic\n");

    uint64_t pages[32];
    memset(pages, 0, sizeof(pages));

    uint64_t p = pmm_alloc_pages(32);
    if (!p){ pmm_free_page(page); return NULL; }

    for (int i = 0; i < 32; i++) pages[i] = p + i * PAGE_SIZE_4KB;

    status = ahci_read(&ahci_regs->ports[0], 32, (8 * 32), pages, 32);
    if (status != 0){ 
        pmm_free_page(page);
        for (int i = 0; i < 32; i++) pmm_free_page(pages[i]);
        return NULL;
    }

    dfs_ctx.sb = sb;
    dfs_ctx.inode_table  = (inode_t *)(pages[0] + DIRECT_OFFSET);
    
    if (dfs_ctx.inode_table[1].type == 0){
        serial_print("[DFS] BUG: inode_table[1] is still zero right after mount!\n");
        for(;;);
    }


    inode_t *root_inode = &dfs_ctx.inode_table[1];

    if (root_inode->type == DFS_TYPE_DIR) serial_print("[DFS] DFS Successfully mounted\n");
    else serial_print("[DFS] Failed to munt DFS\n");
    return root_inode;
}

uint64_t dfs_read(const char *fp, uint8_t *buffer, uint64_t offset, uint64_t size){
    if (!fp || !buffer || !size) return 0;

    inode_t *cur_inode = dfs_get_inode(fp);
    if (!cur_inode || offset >= cur_inode->size) return 0;

    if (cur_inode->size - offset < size) size = cur_inode->size - offset;

    uint64_t start_page = offset / PAGE_SIZE_4KB;
    uint64_t end_page = (offset + size - 1) / PAGE_SIZE_4KB;
    uint64_t page_count = end_page - start_page + 1;

    uint64_t bytes_copied = 0;

    for (uint64_t i = 0; i < page_count; i++){
        uint64_t page_idx = start_page + i;
        uint64_t page_paddr = 0;

        page_cache_t *cache = get_page_cache(cur_inode->inode_num, page_idx);
        if (cache){
            page_paddr = cache->addr;
        } else {
            page_paddr = pmm_alloc_page();
            if (!page_paddr) return bytes_copied;

            int status = ahci_read(&ahci_regs->ports[0], (page_idx + cur_inode->extent.start_block) * 8, 8, &page_paddr, 1);
            if (status != 0){
                pmm_free_page(page_paddr);
                return bytes_copied;
            }

            add_page_to_cache(cur_inode->inode_num, page_idx, page_paddr, 0);
        }

        uint64_t page_offset = (i == 0) ? (offset % PAGE_SIZE_4KB) : 0;
        uint64_t chunk_size = PAGE_SIZE_4KB - page_offset;
        if (chunk_size > (size - bytes_copied)) chunk_size = size - bytes_copied;

        memcpy(buffer + bytes_copied, (void*)(page_paddr + DIRECT_OFFSET + page_offset), chunk_size);
        bytes_copied += chunk_size;
    }

    serial_print("[DFS READ] Successfully read from file\n");
    return bytes_copied;
}

uint64_t dfs_write(const char *fp, uint8_t *buffer, uint64_t offset, uint64_t size){
    if (!fp || !buffer || !size) return 0;

    inode_t *cur_inode = dfs_get_inode(fp);
    if (!cur_inode || offset >= cur_inode->size) return 0;

    if (cur_inode->size - offset < size) size = cur_inode->size - offset;

    uint64_t start_page = offset / PAGE_SIZE_4KB;
    uint64_t end_page = (offset + size - 1) / PAGE_SIZE_4KB;
    uint64_t page_count = end_page - start_page + 1;

    uint64_t bytes_written = 0;

    for (uint64_t i = 0; i < page_count; i++){
        uint64_t page_idx = start_page + i;
        uint64_t page_paddr = 0;

        page_cache_t *cache = get_page_cache(cur_inode->inode_num, page_idx);
        if (cache){
            page_paddr = cache->addr;
            cache->flags |= DIRTY_FLAG;
        } else {
            page_paddr = pmm_alloc_page();
            if (!page_paddr) return bytes_written;

            int status = ahci_read(&ahci_regs->ports[0], (page_idx + cur_inode->extent.start_block) * 8, 8, &page_paddr, 1);
            if (status != 0){
                pmm_free_page(page_paddr);
                return bytes_written;
            }

            add_page_to_cache(cur_inode->inode_num, page_idx, page_paddr, DIRTY_FLAG);
        }

        uint64_t page_offset = (i == 0) ? (offset % PAGE_SIZE_4KB) : 0;
        uint64_t chunk_size = PAGE_SIZE_4KB - page_offset;
        if (chunk_size > (size - bytes_written)) chunk_size = size - bytes_written;

        memcpy((void*)(page_paddr + DIRECT_OFFSET + page_offset), buffer + bytes_written, chunk_size);
        bytes_written += chunk_size;
    }

    serial_print("[DFS WRITE] Successfully wrote to file\n");
    return bytes_written;
}

inode_t *dfs_get_inode(const char *path){
    if (!path) return NULL;

    inode_t *cur_inode = &dfs_ctx.inode_table[1];

    uint64_t phys_buf = pmm_alloc_page();
    if (!phys_buf) return NULL;

    uint64_t virt_buf = phys_buf + DIRECT_OFFSET;
    memset((void*)virt_buf, 0, PAGE_SIZE_4KB);

    while (*path != '\0'){
        if (*path == '/'){
            path++;
            continue;
        }

        int len = 0;
        while (path[len] != '/' && path[len] != '\0') {
            len++;
        }

        if (cur_inode->type == DFS_TYPE_DIR && len > 0){
            uint32_t total_entries = cur_inode->size / sizeof(dir_entry_t);

            int status = ahci_read(&ahci_regs->ports[0], cur_inode->extent.start_block * 8, 8, &phys_buf, 1);
            if (status != 0){
                pmm_free_page(phys_buf);
                return NULL;
            }

            dir_entry_t *entry_list = (dir_entry_t *)virt_buf;
            int found = 0;
            for (uint32_t i = 0; i < total_entries; i++){
                dir_entry_t *entry = &entry_list[i];
                if (memcmp(entry->name, path, len) == 0 && entry->name[len] == '\0'){
                    cur_inode = &dfs_ctx.inode_table[entry->inode_num];
                    found = 1;
                    break;
                }
            }

            if (found){
                path += len;
                continue;
            }

            pmm_free_page(phys_buf);
            return NULL;
        } else {
            pmm_free_page(phys_buf);
            return NULL;
        }
    }

    pmm_free_page(phys_buf);
    return cur_inode;
}

int dfs_file_read(struct FILE *file, const char *buf, size_t count){
	inode_t *inode = (inode_t *)file->private_data;
	if (file->position >= inode->size) return 0;
	if (file->position + count > inode->size) count = inode->size - file->position;

	uint64_t bytes_read = dfs_read(file->fp, buf, file->position, count);
	if (bytes_read == -1) return 0;

	file->position += bytes_read;
	
	return bytes_read;
}

int dfs_file_write(struct FILE *file, const char *buf, size_t count){
	inode_t *inode = (inode_t *)file->private_data;
	if (file->position >= inode->size) return 0;
	if (file->position + count > inode->size) count = inode->size - file->position;

	uint64_t bytes_written = dfs_write(file->fp, buf, file->position, count);
	if (bytes_written == -1) return 0;

	file->position += bytes_written;
	
	return bytes_written;
}

int dfs_file_close(struct FILE *file){
    kfree(file);
	return 0;
}

int dfs_file_sync(struct FILE *file){
	inode_t *inode = (inode_t *)file->private_data;
	uint64_t page_count = (inode->size + PAGE_SIZE_4KB - 1) / PAGE_SIZE_4KB;

	int ret = 0;

	for (int i = 0; i < page_count; i++){
		page_cache_t *cache = get_page_cache(inode->inode_num, i);
		if (cache && (cache->flags & DIRTY_FLAG) && !(cache->flags & WRITEBACK_FLAG)){
			cache->flags |= WRITEBACK_FLAG;
			int status = ahci_write(&ahci_regs->ports[0], (inode->extent.start_block + i) * 8, 8, &cache->addr, 1);
			cache->flags &= ~WRITEBACK_FLAG;
			if (status != 0) ret++;
			else cache->flags &= ~DIRTY_FLAG;
		}
	}

	return ret;
}
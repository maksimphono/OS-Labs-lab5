#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <fcntl.h>
#include <unistd.h>
#include <assert.h>
#include <sys/mman.h> 
#include "fat32.h"

typedef uint8_t byte;
typedef enum {False, True} boolean;
typedef struct {
    uint8_t DIR_Name[12];
    uint32_t DIR_FileSize;
    uint32_t DIR_FrstClus;
} File_info_t;

#define DIR_ENTRY_SIZE 32
#define MAX_FILENAME_LEN 13
#define not(v) (v == False)

struct Fat32BPB *hdr; // 指向 BPB 的数据
byte* disk_mem = NULL;
uint32_t* FAT = NULL;
int mounted = -1; // 是否已挂载成功
FILE* output_file;

int first_data_sector_index = 0;

int get_first_data_sector_index(struct Fat32BPB* hdr) {
    return hdr->BPB_RsvdSecCnt + hdr->BPB_NumFATs * hdr->BPB_FATSz32;
}

int fat2sec(int fat_entry_index) {
    return first_data_sector_index + (fat_entry_index - 2) * hdr->BPB_SecPerClus;
}

int sec2byte(int sector_index) {
    // TODO: recheck correctness:
    return sector_index * hdr->BPB_BytsPerSec;
}

int sec2clus(int sector_index){
    // TODO: recheck correctness:
    return sector_index / hdr->BPB_SecPerClus;
}

size_t locate_first_byte_in_clus(uint32_t cluster_num) {
    // printf("Cluster %llu, first byte = %llu\n", cluster_num, (hdr->BPB_RsvdSecCnt + hdr->BPB_NumFATs * hdr->BPB_FATSz32 + (cluster_num - 2) * hdr->BPB_SecPerClus) * hdr->BPB_BytsPerSec);
    return (hdr->BPB_RsvdSecCnt + hdr->BPB_NumFATs * hdr->BPB_FATSz32 + (cluster_num - 2) * hdr->BPB_SecPerClus) * hdr->BPB_BytsPerSec;
}

void read_32_bytes(byte* result, uint32_t offset) {
    //byte* result = (byte*)malloc(32 * sizeof(byte));
    for (int i = 0; i < DIR_ENTRY_SIZE; i++) {
        result[i] = disk_mem[offset + i];
    }
}

void read_n_bytes(byte* result, uint32_t offset, size_t n) {
    //byte* result = (byte*)malloc(32 * sizeof(byte));
    for (int i = 0; i < n; i++) {
        result[i] = disk_mem[offset + i];
    }
}

void read_n_bytes_from_clus(byte* mem, uint32_t cluster_num, size_t n) {
    uint32_t offset = locate_first_byte_in_clus(cluster_num);
    read_n_bytes(mem, offset, n);
}

void read_full_cluster(byte* mem, uint32_t cluster_num) {
    return read_n_bytes_from_clus(mem, cluster_num, hdr->BPB_BytsPerSec * hdr->BPB_SecPerClus);
}


boolean is_last_clus(uint32_t cluster_num) {
    return (cluster_num >= 0x0FFFFFF8);
}


uint32_t read_u16_le(byte* mem){
    return 0x00000000 | (mem[1] << 8) | mem[0];
}

uint32_t read_u32_le(byte* mem) {
    return (mem[3] << 24) | (mem[2] << 16) | (mem[1] << 8) | mem[0];
}

File_info_t read_file_info(byte* dir_entry) {
    File_info_t info;
    memcpy(info.DIR_Name, dir_entry, 11);
    info.DIR_Name[11] = '\0';
    info.DIR_FileSize = read_u32_le(dir_entry + 28);
    uint32_t high = read_u16_le(dir_entry + 20);
    uint32_t low  = read_u16_le(dir_entry + 26);
    info.DIR_FrstClus = ((high << 16) | low) & 0x0FFFFFFF;
    return info;
}

void read_deleted_file_content(byte* mem, File_info_t info) {
    uint32_t bytes_offset = locate_first_byte_in_clus(info.DIR_FrstClus);
    memcpy(mem, &disk_mem[bytes_offset], info.DIR_FileSize);
    /*
    uint32_t clusters_to_read = info.DIR_FileSize / (hdr->BPB_BytsPerSec * hdr->BPB_SecPerClus);
    uint32_t cluster_num = info.DIR_FrstClus;
    uint32_t pos = 0;

    while (clusters_to_read > 0) {
        read_full_cluster(mem + pos, cluster_num);

        pos += hdr->BPB_BytsPerSec * hdr->BPB_SecPerClus; // move by one cluster
        cluster_num += 1;
        clusters_to_read -= 1;
    }
    */
}

boolean is_directory(byte* entry) {
    return entry[11] == 0x10;
}

boolean is_long_file_name(byte* entry) {
    return (entry[11] & 0x0F) == 0x0F;
}

int strindx(const char* str, char c) {
    char* chr = strchr(str, c);
    if (chr == NULL) return 8;
    return (int)(chr - (char*)str);
}

void read_deleted_file_name(char* filename, byte* entry, size_t offset) {
    memset(filename, 0x0, MAX_FILENAME_LEN * sizeof(char));
    filename[0] = '-'; // copy first character of the name
    byte* buffer = (byte*)malloc(DIR_ENTRY_SIZE);
    //read_32_bytes(buffer, offset + DIR_ENTRY_SIZE);

    File_info_t info = read_file_info(entry);
    int name_len = strindx(info.DIR_Name, ' ') - 1;
    memcpy(filename + 1, &info.DIR_Name[1], name_len);
    if (not(is_directory(buffer))) {
        filename[1 + name_len] = '.';
        memcpy(filename + 2 + name_len, &info.DIR_Name[8], 3);
    }
    //filename[MAX_FILENAME_LEN - 1] = '\0';

    free(buffer);
}

void process_deleted_file(byte* entry, char* name) {
    File_info_t info = read_file_info(entry);
    byte* content = (byte*)malloc(info.DIR_FileSize);
    char* buffer = (char*)malloc(41 * sizeof(char));
    memset(buffer, 0x0, 41 * sizeof(char));
    read_deleted_file_content(content, info);

    //printf("File '%s' of size %d was deleted, data was:\n%s\n", name, info.DIR_FileSize, content);
    //puts("---------------------------------------");
    if (output_file != -1) {
        calculate_sha1((const byte*)content, info.DIR_FileSize, buffer);
        fprintf(output_file, "%s %s\n", name, buffer);
    }
    free(content);
    free(buffer);
}

int process_deleted_directory(uint32_t cluster) {
    int deleted_counter = 0;
    byte* entry = (byte*)malloc(DIR_ENTRY_SIZE);
    uint32_t first_data_sector = hdr->BPB_RsvdSecCnt + hdr->BPB_NumFATs * hdr->BPB_FATSz32;
    uint32_t tot_data_sectors = hdr->BPB_TotSec32 - first_data_sector;
    uint32_t tot_data_clusters = tot_data_sectors / (uint32_t)hdr->BPB_SecPerClus;
    char* name = (char*)malloc(MAX_FILENAME_LEN);

    while (cluster <= tot_data_clusters + 1) {
        uint32_t bytes_offset = (hdr->BPB_RsvdSecCnt + hdr->BPB_NumFATs * hdr->BPB_FATSz32 + (cluster - 2) * hdr->BPB_SecPerClus) * hdr->BPB_BytsPerSec;

        // iterate over all entries in the cluster
        for (uint32_t i = 2 * DIR_ENTRY_SIZE; i < hdr->BPB_SecPerClus * hdr->BPB_BytsPerSec; i += DIR_ENTRY_SIZE) {
            read_32_bytes(entry, bytes_offset + i);
            File_info_t info = read_file_info(entry);
            printf("Deleted Entry: %s\n", info.DIR_Name);
            if (entry[0] == 0x00)  // end of directory
                return deleted_counter;

            read_deleted_file_name(name, entry, bytes_offset + i);
            //read_32_bytes(entry, bytes_offset + i + DIR_ENTRY_SIZE);
            if (is_directory(entry)) {
                File_info_t info = read_file_info(entry);

                deleted_counter += process_deleted_directory(info.DIR_FrstClus);
            } else {
                // it's a deleted file
                process_deleted_file(entry, name);
                deleted_counter += 1;
            }
        }
        // go to the next cluster
        cluster += 1;
    }

    return deleted_counter;
}

int scan_directory(uint32_t cluster, boolean is_root) {
    int deleted_counter = 0;
    byte* entry = (byte*)malloc(DIR_ENTRY_SIZE * sizeof(byte));
    char* filename = (char*)malloc(MAX_FILENAME_LEN);
    uint32_t first_cluster = 0, filesize = 0;
    char* name = (char*)malloc(MAX_FILENAME_LEN);
    File_info_t info;

    while (not(is_last_clus(cluster))) {
        uint32_t bytes_offset = (hdr->BPB_RsvdSecCnt + hdr->BPB_NumFATs * hdr->BPB_FATSz32 + (cluster - 2) * hdr->BPB_SecPerClus) * hdr->BPB_BytsPerSec;
        uint32_t i = (is_root)?0:(2 * DIR_ENTRY_SIZE);

        // iterate over all entries in the cluster
        for (; i < hdr->BPB_SecPerClus * hdr->BPB_BytsPerSec; i += DIR_ENTRY_SIZE) {
            read_32_bytes(entry, bytes_offset + i);
            File_info_t info = read_file_info(entry);
            printf("Entry: %s, first byte: %u\n", info.DIR_Name, locate_first_byte_in_clus(info.DIR_FrstClus));

            if (entry[0] == 0x00)  // end of directory
                return deleted_counter;

            if (entry[0] == 0xE5) {
                // deleted
                // TODO: implement recovery of the deleted file
                read_deleted_file_name(name, entry, bytes_offset + i);
                //read_32_bytes(entry, bytes_offset + i + DIR_ENTRY_SIZE);

                if (is_directory(entry)) {
                    // it's a deleted directory
                    info = read_file_info(entry);
                    // printf("Deleted directory %s\n", name);
                    deleted_counter += process_deleted_directory(info.DIR_FrstClus);
                } else {
                    // it's a deleted file
                    process_deleted_file(entry, name);
                    deleted_counter += 1;
                }
                //i += DIR_ENTRY_SIZE; // need to skip 2 entries

                continue;
            }

            if (is_directory(entry)) {
                // it's a non-deleted directory,
                // need to recursively scan it searching for deleted files in it
                info = read_file_info(entry);
                deleted_counter += scan_directory(info.DIR_FrstClus, False);
                continue;
            }
        }
        // go to the next cluster
        cluster = FAT[cluster] & 0x0FFFFFFF;
    }

    return deleted_counter;
}

int scan_root_directory() {
    uint32_t cluster = hdr->BPB_RootClus;
    return scan_directory(cluster, True);
}

    

void print_BPB_info() {
    if (hdr == NULL) return;
    printf("Some of the information about BPB is as follows\n");
    printf("OEM-ID \"%s\", \n", hdr->BS_oemName);
    printf("sectors/cluster %d, \n", hdr->BPB_SecPerClus);
    printf("bytes/sector %d, \n", hdr->BPB_BytsPerSec);
    printf("sectors %d, \n", hdr->BPB_TotSec32);
    printf("sectors/FAT %d, \n", hdr->BPB_FATSz32);
    printf("FATs %d, \n", hdr->BPB_NumFATs);
    printf("reserved sectors %d, \n", hdr->BPB_RsvdSecCnt);
    printf("Root start ckuster # %d, \n", hdr->BPB_RootClus);
}

// 扫描并恢复FAT32文件系统中的所有已删除文件
int fat_recovery(const char *image_path) {
    // TODO: implement FAT file recovery
    fat_mount(image_path);
    if (mounted == -1) 
        return -1;
    first_data_sector_index = get_first_data_sector_index(hdr);
    int first_cluster_of_root = hdr->BPB_RootClus;
    
    //uint32_t cluster = first_cluster_of_root;
    //read_32_bytes(entry, cluster * 8 * 512);
    //printf("%s", );
    int deleted_counter = -1;
    output_file = fopen("fat32-2025fall/output.txt", "w");
    if (output_file == -1)
        return -1;
    deleted_counter = scan_root_directory();
    printf("\nFound %d deleted files\n", deleted_counter);
    fclose(output_file);

    return deleted_counter;
}

// 挂载磁盘镜像
int fat_mount(const char *image_path) {
    // 只读模式打开磁盘镜像
    int fd = open(image_path, O_RDWR);
    if (fd < 0){
        // 打开失败
        return -1;
    }
    // 获取磁盘镜像的大小
    off_t size = lseek(fd, 0, SEEK_END);
    if (size == -1){
        // 获取失败
        return -1;
    }
    
    // 将磁盘镜像映射到内存
    hdr = (struct Fat32BPB *)mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
    
    size_t fat_size = hdr->BPB_FATSz32 * hdr->BPB_BytsPerSec;
    size_t reserved_size = hdr->BPB_RsvdSecCnt * hdr->BPB_BytsPerSec;
    
    disk_mem = (byte*)mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
    FAT = (uint32_t*)mmap(NULL, fat_size, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, reserved_size);
    if (hdr == (void *)-1){
        // 映射失败
        return -1;
    }
    // 关闭文件
    close(fd);

    assert(hdr->Signature_word == 0xaa55); // MBR 的最后两个字节应该是 0x55 和 0xaa
    assert((hdr->BPB_TotSec32 * hdr->BPB_BytsPerSec) == size / hdr->BPB_BytsPerSec / hdr->BPB_SecPerTrk * hdr->BPB_BytsPerSec * hdr->BPB_SecPerTrk); // 不相等表明文件的 FAT32 文件系统参数可能不正确

    // 打印 BPB 的部分信息
    print_BPB_info();

    // 挂载成功
    mounted = 0;
    return 0;
}

// 计算 SHA1 签名
static int calculate_sha1(const byte *data, uint32_t size, char *buf) {
    char temp_path[] = "/tmp/calculate_sha1_XXXXXX";
    int fd = mkstemp(temp_path);
    if (fd < 0) return -1;

    // 写入数据
    write(fd, data, size);
    close(fd);

    // 执行 sha1sum 命令
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "sha1sum %s", temp_path);
    FILE *fp = popen(cmd, "r");
    if (!fp) {
        unlink(temp_path);
        return -1;
    }
    int result = (fscanf(fp, "%40s", buf) == 1) ? 0 : -1;
    pclose(fp);
    unlink(temp_path);
    return result;
}
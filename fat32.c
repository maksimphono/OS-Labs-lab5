#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <fcntl.h>
#include <unistd.h>
#include <assert.h>
#include <sys/mman.h> 
#include "fat32.h"

struct Fat32BPB *hdr; // 指向 BPB 的数据
int mounted = -1; // 是否已挂载成功

typedef struct Fat32BPB Fat32BPB_t;

int get_first_data_sector_index(struct Fat32BPB* hdr) {
    return hdr->BPB_RsvdSecCnt + hdr->BPB_NumFATs * hdr->BPB_FATSz32;
}

// 扫描并恢复FAT32文件系统中的所有已删除文件
int fat_recovery(const char *image_path) {
    // TODO: implement FAT file recovery
    Fat32BPB_t* hdr = fat_mount(image_path);
    int first_data_sector_index = get_first_data_sector_index(hdr);
    
    
    return -1;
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
    if (hdr == (void *)-1){
        // 映射失败
        return -1;
    }
    // 关闭文件
    close(fd);

    assert(hdr->Signature_word == 0xaa55); // MBR 的最后两个字节应该是 0x55 和 0xaa
    assert((hdr->BPB_TotSec32 * hdr->BPB_BytsPerSec) == size / hdr->BPB_BytsPerSec / hdr->BPB_SecPerTrk * hdr->BPB_BytsPerSec * hdr->BPB_SecPerTrk); // 不相等表明文件的 FAT32 文件系统参数可能不正确

    // 打印 BPB 的部分信息
    printf("Some of the information about BPB is as follows\n");
    printf("OEM-ID \"%s\", \n", hdr->BS_oemName);
    printf("sectors/cluster %d, \n", hdr->BPB_SecPerClus);
    printf("bytes/sector %d, \n", hdr->BPB_BytsPerSec);
    printf("sectors %d, \n", hdr->BPB_TotSec32);
    printf("sectors/FAT %d, \n", hdr->BPB_FATSz32);
    printf("FATs %d, \n", hdr->BPB_NumFATs);
    printf("reserved sectors %d, \n", hdr->BPB_RsvdSecCnt);

    // 挂载成功
    mounted = 0;
    return 0;
}

// 计算 SHA1 签名
static int calculate_sha1(const uint8_t *data, uint32_t size, char *buf) {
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
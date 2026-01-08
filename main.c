#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "fat32.h"


int main() {
    // 测试文件恢复
    int recovered_count = fat_recovery("fat32.img"); // fat32.img
    assert(recovered_count >= 0);
    return 0;
}


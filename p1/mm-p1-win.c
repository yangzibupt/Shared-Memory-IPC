#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include <psapi.h>
#include <string.h>
#include <errno.h>
#include "shared_mem_win.h"

SYSTEM_INFO sysInfo;

void execute_operation(shared_data_t* shm_data, int op_index) {
    int oper = shm_data->operations[op_index].oper;
    int start = shm_data->operations[op_index].start;
    int block = shm_data->operations[op_index].block;
    int protection = shm_data->operations[op_index].protection;

    DWORD base = 1UL << 28;
    LPVOID addr = (LPVOID)(base + start * sysInfo.dwPageSize);
    char result[256];

    switch (oper) {
    case 0: { // VirtualAlloc
        SIZE_T size = block * sysInfo.dwPageSize;
        LPVOID alloc_result = VirtualAlloc(addr, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (alloc_result == NULL) {
            DWORD error = GetLastError();
            snprintf(result, sizeof(result), "VirtualAlloc failed: error %lu", error);
        }
        else {
            snprintf(result, sizeof(result), "VirtualAlloc: addr = %p, pages = %d", alloc_result, block);
        }
        break;
    }
    case 1: { // VirtualFree
        SIZE_T size = block * sysInfo.dwPageSize;
        if (VirtualFree(addr, 0, MEM_RELEASE)) {
            snprintf(result, sizeof(result), "VirtualFree:  addr = %p, pages = %d", addr, block);
        }
        else {
            DWORD error = GetLastError();
            snprintf(result, sizeof(result), "VirtualFree failed: error %lu", error);
        }
        break;
    }
    case 2: { // VirtualLock
        SIZE_T size = block * sysInfo.dwPageSize;
        if (VirtualLock(addr, size)) {
            snprintf(result, sizeof(result), "VirtualLock:  addr = %p, pages = %d", addr, block);
        }
        else {
            DWORD error = GetLastError();
            snprintf(result, sizeof(result), "VirtualLock failed: error %lu", error);
        }
        break;
    }
    case 3: { // VirtualUnlock
        SIZE_T size = block * sysInfo.dwPageSize;
        if (VirtualUnlock(addr, size)) {
            snprintf(result, sizeof(result), "VirtualUnlock:addr = %p, pages = %d", addr, block);
        }
        else {
            DWORD error = GetLastError();
            snprintf(result, sizeof(result), "VirtualUnlock failed: error %lu", error);
        }
        break;
    }
    case 4: { // write
        char* ptr = (char*)addr;
        for (int i = 0; i < block * (int)sysInfo.dwPageSize; i++) {
            ptr[i] = (char)(i % 256);
        }
        snprintf(result, sizeof(result), "write:   addr = %p, pages = %d", addr, block);
        break;
    }
    case 5: { // read
        char* ptr = (char*)addr;
        char data_str[64] = "";
        for (int i = 0; i < 16 && i < block * (int)sysInfo.dwPageSize; i++) {
            char temp[8];
            snprintf(temp, sizeof(temp), "%02x ", (unsigned char)ptr[i]);
            strcat_s(data_str, sizeof(data_str), temp);
        }
        snprintf(result, sizeof(result), "read:    addr = %p, pages = %d, data: %s", addr, block, data_str);
        break;
    }
    default:
        snprintf(result, sizeof(result), "Unknown operation: %d", oper);
    }

    strncpy_s(shm_data->op_result, sizeof(shm_data->op_result), result, _TRUNCATE);
}

void load_operations_from_file(shared_data_t* shm_data, const char* filename) {
    FILE* fp;
    fopen_s(&fp, filename, "r");
    if (!fp) {
        printf("P1: Failed to open input file: %s\n", filename);
        return;
    }

    int count = 0;
    while (fscanf_s(fp, "%d%d%d%d",
        &shm_data->operations[count].oper,
        &shm_data->operations[count].start,
        &shm_data->operations[count].block,
        &shm_data->operations[count].protection) == 4) {
        count++;
        if (count >= MAX_OPS) break;
    }

    shm_data->operation_count = count;
    fclose(fp);
    printf("P1: Loaded %d operations from %s\n", count, filename);
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        printf("Usage: %s <shm_name>\n", argv[0]);
        return 1;
    }

    GetSystemInfo(&sysInfo);
    printf("P1: Process started, PID = %lu\n", GetCurrentProcessId());

    // 打开文件映射
    HANDLE hMapFile = OpenFileMappingA(
        FILE_MAP_ALL_ACCESS,
        FALSE,
        argv[1]
    );

    if (hMapFile == NULL) {
        printf("P1: Could not open file mapping object (%lu).\n", GetLastError());
        printf("P1: Make sure P2 is running first!\n");
        return 1;
    }

    shared_data_t* shm_data = (shared_data_t*)MapViewOfFile(
        hMapFile,
        FILE_MAP_ALL_ACCESS,
        0,
        0,
        sizeof(shared_data_t)
    );

    if (shm_data == NULL) {
        printf("P1: Could not map view of file (%lu).\n", GetLastError());
        CloseHandle(hMapFile);
        return 1;
    }

    // 设置P1的PID
    shm_data->p1_pid = GetCurrentProcessId();

    // 打开信号量 - 使用局部变量
    char sem_name1[256], sem_name2[256];
    snprintf(sem_name1, sizeof(sem_name1), "%s_sem1", argv[1]);
    snprintf(sem_name2, sizeof(sem_name2), "%s_sem2", argv[1]);

    printf("P1: Opening semaphores...\n");
    HANDLE sem_p1 = OpenSemaphoreA(SEMAPHORE_ALL_ACCESS, FALSE, sem_name1);
    HANDLE sem_p2 = OpenSemaphoreA(SEMAPHORE_ALL_ACCESS, FALSE, sem_name2);

    if (sem_p1 == NULL || sem_p2 == NULL) {
        DWORD error = GetLastError();
        printf("P1: Failed to open semaphores (Error: %lu)\n", error);
        printf("P1: Make sure P2 is running first!\n");
        UnmapViewOfFile(shm_data);
        CloseHandle(hMapFile);
        return 1;
    }
    printf("P1: Semaphores opened successfully.\n");

    // 加载操作序列
    load_operations_from_file(shm_data, "input.txt");

    // 通知P2
    printf("P1: Signaling P2 that I'm ready...\n");
    if (!ReleaseSemaphore(sem_p1, 1, NULL)) {
        DWORD error = GetLastError();
        printf("P1: Failed to signal sem_p1 (Error: %lu).\n", error);
    }
    else {
        printf("P1: Successfully signaled P2.\n");
    }

    // 等待P2启动信号
    printf("P1: Waiting for P2 to start operations...\n");
    if (WaitForSingleObject(sem_p2, INFINITE) != WAIT_OBJECT_0) {
        printf("P1: Failed to wait for sem_p2 (%lu).\n", GetLastError());
    }
    else {
        printf("P1: Received start signal from P2.\n");
    }

    // 执行所有操作 - 修复的同步逻辑
    for (int i = 0; i < shm_data->operation_count; i++) {
        printf("P1: Waiting for permission to execute operation %d...\n", i + 1);

        // 等待P2允许执行当前操作
        if (WaitForSingleObject(sem_p2, 10000) != WAIT_OBJECT_0) {
            printf("P1: Timeout waiting for P2 permission for operation %d\n", i + 1);
            break;
        }

        printf("P1: Executing operation %d...\n", i + 1);
        execute_operation(shm_data, i);
        shm_data->current_op = i;

        printf("P1: Operation %d completed: %s\n", i + 1, shm_data->op_result);
        printf("P1: Signaling P2 that operation %d is done...\n", i + 1);

        // 通知P2操作完成
        if (!ReleaseSemaphore(sem_p1, 1, NULL)) {
            DWORD error = GetLastError();
            printf("P1: Failed to signal sem_p1 for operation %d (Error: %lu).\n", i + 1, error);
            break;
        }
        printf("P1: Successfully signaled operation %d completion.\n", i + 1);
    }

    // 安全清理
    printf("P1: Starting cleanup...\n");

    if (sem_p1 != NULL) {
        CloseHandle(sem_p1);
        printf("P1: sem_p1 closed.\n");
    }
    if (sem_p2 != NULL) {
        CloseHandle(sem_p2);
        printf("P1: sem_p2 closed.\n");
    }

    if (shm_data != NULL) {
        UnmapViewOfFile(shm_data);
        printf("P1: Shared memory unmapped.\n");
    }

    if (hMapFile != NULL) {
        CloseHandle(hMapFile);
        printf("P1: File mapping closed.\n");
    }

    printf("P1: All operations completed, exiting.\n");
    return 0;
}
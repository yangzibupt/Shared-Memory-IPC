#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include <psapi.h>
#include <string.h>
#include <errno.h>
#include "shared_mem_win.h"

SYSTEM_INFO sysInfo;

void show_system_meminfo(void) {
    printf("=== System Memory Information ===\n");
    GetSystemInfo(&sysInfo);
    printf("PageSize = %lu B\n", sysInfo.dwPageSize);

    MEMORYSTATUSEX statex;
    statex.dwLength = sizeof(statex);

    if (GlobalMemoryStatusEx(&statex)) {
        printf("TotalPhys: %I64u KB\n", statex.ullTotalPhys / 1024);
        printf("AvailPhys: %I64u KB\n", statex.ullAvailPhys / 1024);
        printf("TotalVirtual: %I64u KB\n", statex.ullTotalVirtual / 1024);
    }
    else {
        printf("Failed to get memory status\n");
    }
    printf("=================================\n");
}

void show_process_meminfo(DWORD pid) {
    if (pid == 0) {
        printf("Invalid PID\n");
        return;
    }

    HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (hProcess == NULL) {
        printf("Cannot open process %lu for monitoring (Error: %lu)\n", pid, GetLastError());
        return;
    }

    PROCESS_MEMORY_COUNTERS_EX pmc;
    if (GetProcessMemoryInfo(hProcess, (PROCESS_MEMORY_COUNTERS*)&pmc, sizeof(pmc))) {
        printf("=== Process Memory Information (PID: %lu) ===\n", pid);
        printf("PrivateUsage: %zu KB\n", pmc.PrivateUsage / 1024);
        printf("WorkingSetSize: %zu KB\n", pmc.WorkingSetSize / 1024);
        printf("PeakWorkingSetSize: %zu KB\n", pmc.PeakWorkingSetSize / 1024);
        printf("PagefileUsage: %zu KB\n", pmc.PagefileUsage / 1024);
    }
    else {
        printf("Failed to get process memory info (Error: %lu)\n", GetLastError());
    }
    printf("==========================================\n");

    CloseHandle(hProcess);
}

void load_operations_from_file(shared_data_t* shm_data, const char* filename) {
    FILE* fp;
    if (fopen_s(&fp, filename, "r") != 0 || fp == NULL) {
        printf("P2: Failed to open input file: %s (Error: %d)\n", filename, errno);
        return;
    }

    int count = 0;
    int oper, start, block, protection;

    while (fscanf_s(fp, "%d%d%d%d", &oper, &start, &block, &protection) == 4) {
        if (count < MAX_OPS) {
            shm_data->operations[count].oper = oper;
            shm_data->operations[count].start = start;
            shm_data->operations[count].block = block;
            shm_data->operations[count].protection = protection;
            count++;
        }
        else {
            break;
        }
    }

    shm_data->operation_count = count;
    fclose(fp);
    printf("P2: Loaded %d operations from %s\n", count, filename);
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        printf("Usage: %s <shm_name>\n", argv[0]);
        return 1;
    }

    printf("P2: Monitor process started, PID = %lu\n", GetCurrentProcessId());
    show_system_meminfo();

    // 创建文件映射（共享内存）
    HANDLE hMapFile = CreateFileMappingA(
        INVALID_HANDLE_VALUE,
        NULL,
        PAGE_READWRITE,
        0,
        sizeof(shared_data_t),
        argv[1]
    );

    if (hMapFile == NULL) {
        DWORD error = GetLastError();
        printf("P2: Could not create file mapping object (Error: %lu).\n", error);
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
        DWORD error = GetLastError();
        printf("P2: Could not map view of file (Error: %lu).\n", error);
        CloseHandle(hMapFile);
        return 1;
    }

    // 初始化共享内存
    ZeroMemory(shm_data, sizeof(shared_data_t));

    // 创建信号量 - 使用局部变量
    char sem_name1[256], sem_name2[256];
    if (_snprintf_s(sem_name1, sizeof(sem_name1), _TRUNCATE, "%s_sem1", argv[1]) < 0) {
        printf("P2: Failed to create semaphore name 1\n");
        UnmapViewOfFile(shm_data);
        CloseHandle(hMapFile);
        return 1;
    }

    if (_snprintf_s(sem_name2, sizeof(sem_name2), _TRUNCATE, "%s_sem2", argv[1]) < 0) {
        printf("P2: Failed to create semaphore name 2\n");
        UnmapViewOfFile(shm_data);
        CloseHandle(hMapFile);
        return 1;
    }

    printf("P2: Creating semaphores...\n");
    HANDLE sem_p1 = CreateSemaphoreA(NULL, 0, 1, sem_name1);
    HANDLE sem_p2 = CreateSemaphoreA(NULL, 0, 1, sem_name2);

    if (sem_p1 == NULL || sem_p2 == NULL) {
        DWORD error = GetLastError();
        printf("P2: Failed to create semaphores (Error: %lu)\n", error);
        UnmapViewOfFile(shm_data);
        CloseHandle(hMapFile);
        return 1;
    }
    printf("P2: Semaphores created successfully.\n");

    // 加载操作序列
    load_operations_from_file(shm_data, "input.txt");

    printf("P2: Waiting for P1 to start...\n");

    // 等待P1连接
    DWORD waitResult = WaitForSingleObject(sem_p1, 30000);
    if (waitResult != WAIT_OBJECT_0) {
        DWORD error = GetLastError();
        if (waitResult == WAIT_TIMEOUT) {
            printf("P2: Timeout waiting for P1 to start\n");
        }
        else {
            printf("P2: Failed to wait for sem_p1 (Error: %lu, Result: %lu).\n", error, waitResult);
        }
        CloseHandle(sem_p1);
        CloseHandle(sem_p2);
        UnmapViewOfFile(shm_data);
        CloseHandle(hMapFile);
        return 1;
    }

    printf("P2: P1 connected, PID = %lu\n", shm_data->p1_pid);
    show_process_meminfo(shm_data->p1_pid);

    // 通知P1开始执行（启动信号）
    if (!ReleaseSemaphore(sem_p2, 1, NULL)) {
        DWORD error = GetLastError();
        printf("P2: Failed to signal sem_p2 (Error: %lu).\n", error);
        CloseHandle(sem_p1);
        CloseHandle(sem_p2);
        UnmapViewOfFile(shm_data);
        CloseHandle(hMapFile);
        return 1;
    }
    printf("P2: Successfully signaled P1 to start operations.\n");

    // 监控循环 - 修复的同步逻辑
    for (int i = 0; i < shm_data->operation_count; i++) {
        // 先通知P1执行当前操作
        printf("P2: Signaling P1 to execute operation %d...\n", i + 1);
        if (!ReleaseSemaphore(sem_p2, 1, NULL)) {
            DWORD error = GetLastError();
            printf("P2: Failed to signal sem_p2 for operation %d (Error: %lu).\n", i + 1, error);
            break;
        }

        // 然后等待P1完成
        printf("P2: Waiting for operation %d to complete...\n", i + 1);
        waitResult = WaitForSingleObject(sem_p1, 10000);
        if (waitResult != WAIT_OBJECT_0) {
            DWORD error = GetLastError();
            if (waitResult == WAIT_TIMEOUT) {
                printf("P2: Timeout waiting for operation %d\n", i + 1);
            }
            else {
                printf("P2: Failed to wait for sem_p1 in operation %d (Error: %lu).\n", i + 1, error);
            }
            break;
        }

        printf("\n=== Operation %d/%d ===\n", i + 1, shm_data->operation_count);
        printf("Operation: %s\n", shm_data->op_result);
        show_process_meminfo(shm_data->p1_pid);
    }

    printf("\nP2: All operations monitored, waiting for P1 to exit...\n");
    Sleep(2000);

    // 安全清理
    printf("P2: Starting cleanup...\n");

    if (sem_p1 != NULL) {
        CloseHandle(sem_p1);
        printf("P2: sem_p1 closed.\n");
    }
    if (sem_p2 != NULL) {
        CloseHandle(sem_p2);
        printf("P2: sem_p2 closed.\n");
    }

    if (shm_data != NULL) {
        UnmapViewOfFile(shm_data);
        printf("P2: Shared memory unmapped.\n");
    }

    if (hMapFile != NULL) {
        CloseHandle(hMapFile);
        printf("P2: File mapping closed.\n");
    }

    printf("P2: Monitor process exiting.\n");
    return 0;
}
#ifndef SHARED_MEM_WIN_H
#define SHARED_MEM_WIN_H

#include <windows.h>

#define MAX_OPS 100
#define OP_RESULT_SIZE 256

typedef struct {
    int oper;
    int start;
    int block;
    int protection;
} operation_t;

typedef struct {
    DWORD p1_pid;
    int operation_count;
    int current_op;
    operation_t operations[MAX_OPS];
    char op_result[OP_RESULT_SIZE];
} shared_data_t;

#endif
# 共享内存进程间通信 (Shared Memory IPC)

一个基于 Windows 内存映射文件和信号量的双进程通信系统，展示了操作系统中的进程间通信（IPC）和虚拟内存管理技术。

## 功能特点

- 使用 `CreateFileMappingA` / `OpenFileMappingA` 实现共享内存
- 使用信号量（`CreateSemaphoreA` / `WaitForSingleObject`）实现同步
- 支持 `VirtualAlloc`、`VirtualFree`、`VirtualLock`、`VirtualUnlock` 等虚拟内存操作
- 从 `input.txt` 加载操作序列
- 双进程协作架构

## 项目结构

```
├── p1/
│   ├── mm-p1-win.c      # 进程1：主控程序，加载操作并写入共享内存
│   ├── shared_mem_win.h  # 共享内存头文件
│   └── input.txt         # 操作序列输入文件
├── p2/
│   ├── mm-p2-win.c       # 进程2：执行程序，读取并执行共享内存中的操作
│   ├── shared_mem_win.h  # 共享内存头文件
│   └── input.txt         # 操作序列输入文件
```

## 支持的操作

| 操作码 | 操作 | 说明 |
|--------|------|------|
| 0 | `VirtualAlloc` | 分配虚拟内存页 |
| 1 | `VirtualFree` | 释放虚拟内存页 |
| 2 | `VirtualLock` | 锁定物理内存页 |
| 3 | `VirtualUnlock` | 解锁物理内存页 |
| 4 | 读内存 | 从指定地址读取数据 |
| 5 | 写内存 | 向指定地址写入数据 |

## 编译与运行

### Visual Studio 2019
分别打开 `p1.sln` 和 `p2.sln` 编译。

### 运行步骤
1. 先运行 `p1.exe`（主控进程）
2. 再运行 `p2.exe`（执行进程）
3. 观察通信结果

### MinGW/GCC
```bash
gcc p1/mm-p1-win.c -o p1.exe -lpsapi
gcc p2/mm-p2-win.c -o p2.exe -lpsapi
```

## 输入文件格式 (`input.txt`)

```
操作码 起始地址 页数 保护属性
0 0 4 4    # 从第0页开始分配4页
5 0 4 0    # 向第0页写入数据
4 0 4 0    # 从第0页读取数据
1 0 4 0    # 释放第0页开始的4页
```

## 适用课程

- 操作系统
- 计算机系统结构

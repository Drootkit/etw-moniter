/*
 * ETW Event Consumer - DLL Entry Point
 * Provides exported function for consuming ETW events from other applications.
 *
 * Build: cl /W4 /LD etw_consumer_dll.c etw_core.c /link tdh.lib advapi32.lib /DEF:etw_consumer.def
 */

#define _CRT_SECURE_NO_WARNINGS
#define ETW_CONSUMER_DLL_EXPORTS

#ifdef _MSC_VER
#pragma warning(disable: 4201)
#endif

/* DLL导出宏 */
#ifdef ETW_CONSUMER_DLL_EXPORTS
#define ETW_CONSUMER_API __declspec(dllexport)
#else
#define ETW_CONSUMER_API __declspec(dllimport)
#endif

#include "etw_core.h"
#include <stdio.h>
#include <string.h>

/* DLL内部线程上下文 */
typedef struct _DLL_THREAD_CTX {
    ETW_CONSUMER_CONFIG config;
    HANDLE              hThread;
    volatile BOOL       running;
} DLL_THREAD_CTX;

static DLL_THREAD_CTX g_ThreadCtx = {0};

/*
 * DLL线程函数：在独立线程中运行ETW消费
 */
static DWORD WINAPI DllConsumerThread(LPVOID lpParam)
{
    DLL_THREAD_CTX* pCtx = (DLL_THREAD_CTX*)lpParam;

    if (EtwCoreInit() != 0) {
        wprintf(L"Error: EtwCoreInit failed\n");
        pCtx->running = FALSE;
        return 1;
    }

    EtwCoreStart(&pCtx->config);
    pCtx->running = FALSE;
    return 0;
}

/*
 * 导出函数：启动ETW事件消费
 *
 * 参数：
 *   providerName   - ETW Provider名称（如"Microsoft-Windows-DotNETRuntime"）
 *   filterProcList - 过滤进程名数组（最多ETW_MAX_FILTER_PROCS个），传NULL表示不过滤
 *   filterProcCount - 过滤进程数量，0表示不过滤
 *
 * 返回：成功返回0，失败返回非0
 *
 * 说明：该函数在内部创建线程进行ETW消费，不会阻塞调用线程。
 *       调用EtwConsumerStop()停止消费。
 */
ETW_CONSUMER_API int __cdecl EtwConsumerStart(
    const char* providerName,
    const char filterProcList[][ETW_MAX_PROC_NAME],
    int filterProcCount)
{
    int i;

    if (!providerName) {
        wprintf(L"Error: providerName is NULL\n");
        return 1;
    }

    /* 如果已有消费线程在运行，先停止 */
    if (g_ThreadCtx.running) {
        EtwCoreStop();
        WaitForSingleObject(g_ThreadCtx.hThread, 5000);
        CloseHandle(g_ThreadCtx.hThread);
        g_ThreadCtx.hThread = NULL;
    }

    /* 初始化配置 */
    memset(&g_ThreadCtx.config, 0, sizeof(g_ThreadCtx.config));
    g_ThreadCtx.config.providerName = providerName;

    /* 复制过滤进程列表 */
    if (filterProcList && filterProcCount > 0) {
        int count = filterProcCount;
        if (count > ETW_MAX_FILTER_PROCS) count = ETW_MAX_FILTER_PROCS;
        g_ThreadCtx.config.filterProcCount = count;
        for (i = 0; i < count; i++) {
            strncpy(g_ThreadCtx.config.filterProcs[i],
                    filterProcList[i], ETW_MAX_PROC_NAME - 1);
            g_ThreadCtx.config.filterProcs[i][ETW_MAX_PROC_NAME - 1] = '\0';
        }
    }

    /* 创建消费线程 */
    g_ThreadCtx.running = TRUE;
    g_ThreadCtx.hThread = CreateThread(NULL, 0, DllConsumerThread, &g_ThreadCtx, 0, NULL);
    if (!g_ThreadCtx.hThread) {
        wprintf(L"Error: CreateThread failed\n");
        g_ThreadCtx.running = FALSE;
        return 1;
    }

    return 0;
}

/*
 * 导出函数：停止ETW事件消费
 *
 * 返回：成功返回0，失败返回非0
 */
ETW_CONSUMER_API int __cdecl EtwConsumerStop(void)
{
    if (!g_ThreadCtx.running) {
        return 0;
    }

    EtwCoreStop();

    if (g_ThreadCtx.hThread) {
        WaitForSingleObject(g_ThreadCtx.hThread, 5000);
        CloseHandle(g_ThreadCtx.hThread);
        g_ThreadCtx.hThread = NULL;
    }

    return 0;
}

/*
 * 导出函数：检查消费是否正在运行
 *
 * 返回：正在运行返回非0，否则返回0
 */
ETW_CONSUMER_API int __cdecl EtwConsumerIsRunning(void)
{
    return g_ThreadCtx.running ? 1 : 0;
}

/*
 * DLL入口点
 */
BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved)
{
    (void)hinstDLL;
    (void)lpvReserved;

    switch (fdwReason) {
        case DLL_PROCESS_DETACH:
            /* 进程退出时停止消费 */
            if (g_ThreadCtx.running) {
                EtwCoreStop();
                if (g_ThreadCtx.hThread) {
                    WaitForSingleObject(g_ThreadCtx.hThread, 3000);
                    CloseHandle(g_ThreadCtx.hThread);
                    g_ThreadCtx.hThread = NULL;
                }
            }
            break;
    }
    return TRUE;
}

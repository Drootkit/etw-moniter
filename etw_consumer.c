/*
 * ETW Event Consumer - EXE Entry Point
 * Parses command line arguments and starts ETW event consumption.
 *
 * Usage: etw_consumer.exe <ProviderName> [-p proc1.exe,proc2.exe,...]
 *
 * Examples:
 *   etw_consumer.exe Microsoft-Windows-DotNETRuntime
 *   etw_consumer.exe Microsoft-Windows-DotNETRuntime -p dotnet.exe,myapp.exe
 */

#define _CRT_SECURE_NO_WARNINGS

#ifdef _MSC_VER
#pragma warning(disable: 4201)
#endif

#include "etw_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * 解析进程过滤参数
 * 参数：arg - 逗号分隔的进程名列表（如"aaa.exe,bbb.exe,ccc.exe"）
 *       config - 输出的配置结构体
 */
static int ParseFilterProcs(const char* arg, ETW_CONSUMER_CONFIG* config)
{
    char buffer[ETW_MAX_FILTER_PROCS * ETW_MAX_PROC_NAME];
    char* token;
    char* context = NULL;

    strncpy(buffer, arg, sizeof(buffer) - 1);
    buffer[sizeof(buffer) - 1] = '\0';

    config->filterProcCount = 0;
    token = strtok_s(buffer, ",", &context);
    while (token && config->filterProcCount < ETW_MAX_FILTER_PROCS) {
        /* 跳过前导空格 */
        while (*token == ' ') token++;
        strncpy(config->filterProcs[config->filterProcCount], token, ETW_MAX_PROC_NAME - 1);
        config->filterProcs[config->filterProcCount][ETW_MAX_PROC_NAME - 1] = '\0';
        config->filterProcCount++;
        token = strtok_s(NULL, ",", &context);
    }

    return config->filterProcCount > 0 ? 0 : 1;
}

/*
 * 打印使用说明
 */
static void PrintUsage(const char* exeName)
{
    wprintf(L"Usage: %hs <ProviderName> [-p proc1.exe,proc2.exe,...]\n", exeName);
    wprintf(L"\nETW Event Consumer Tool\n");
    wprintf(L"Consumes ETW events by provider name and prints all fields.\n");
    wprintf(L"\nArguments:\n");
    wprintf(L"  ProviderName          ETW provider name\n");
    wprintf(L"  -p proc1.exe,...      Filter by process names (max %d)\n", ETW_MAX_FILTER_PROCS);
    wprintf(L"\nExamples:\n");
    wprintf(L"  %hs Microsoft-Windows-DotNETRuntime\n", exeName);
    wprintf(L"  %hs Microsoft-Windows-DotNETRuntime -p dotnet.exe,myapp.exe\n", exeName);
    wprintf(L"\nTo list available providers:\n");
    wprintf(L"  logman query providers\n");
}

/*
 * 控制台信号处理
 * 使用静态标志防止重入（Ctrl+C信号可能被多次触发）
 */
static volatile LONG s_StopRequested = 0;

static BOOL WINAPI ConsoleHandler(DWORD ctrlType)
{
    if (ctrlType == CTRL_C_EVENT || ctrlType == CTRL_BREAK_EVENT) {
        if (InterlockedCompareExchange(&s_StopRequested, 1, 0) == 0) {
            wprintf(L"\nStopping ETW consumer...\n");
            EtwCoreStop();
        }
        return TRUE;
    }
    return FALSE;
}

/*
 * 主函数
 */
int main(int argc, char* argv[])
{
    ETW_CONSUMER_CONFIG config;
    int i;

    if (argc < 2) {
        PrintUsage(argv[0]);
        return 1;
    }

    /* 初始化配置 */
    memset(&config, 0, sizeof(config));
    config.providerName = argv[1];

    /* 解析可选参数 */
    for (i = 2; i < argc; i++) {
        if (strcmp(argv[i], "-p") == 0 && i + 1 < argc) {
            i++;
            if (ParseFilterProcs(argv[i], &config) != 0) {
                wprintf(L"Error: Invalid process filter\n");
                return 1;
            }
        } else {
            wprintf(L"Error: Unknown argument '%hs'\n", argv[i]);
            PrintUsage(argv[0]);
            return 1;
        }
    }

    SetConsoleCtrlHandler(ConsoleHandler, TRUE);

    wprintf(L"ETW Event Consumer Tool\n");

    /* 初始化引擎 */
    if (EtwCoreInit() != 0) {
        return 1;
    }

    /* 启动消费（阻塞） */
    return EtwCoreStart(&config);
}

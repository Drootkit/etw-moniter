/*
 * ETW核心功能实现
 * 提供ETW事件消费的核心逻辑，包括进程过滤和进程名解析
 *
 * Unicode处理策略：
 * ETW事件的元数据（事件名称、属性名称、消息等）均为UTF-16编码。
 * 所有输出统一使用wprintf，确保Unicode内容正确显示。
 */

#define _CRT_SECURE_NO_WARNINGS

#ifdef _MSC_VER
#pragma warning(disable: 4201)
#endif

#include "etw_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tlhelp32.h>

#define MAX_SESSION_NAME  256
#define MAX_PROP_VALUE    2048

/* TDH函数指针 */
static PFN_TdhGetEventInformation pfnTdhGetEventInformation = NULL;
static PFN_TdhGetPropertySize     pfnTdhGetPropertySize = NULL;
static PFN_TdhGetProperty         pfnTdhGetProperty = NULL;
static PFN_TdhFormatProperty      pfnTdhFormatProperty = NULL;
static PFN_TdhEnumerateProviders  pfnTdhEnumerateProviders = NULL;

/* ETW API函数指针 */
static PFN_StartTraceW    pfnStartTraceW = NULL;
static PFN_ControlTraceW  pfnControlTraceW = NULL;
static PFN_EnableTraceEx2 pfnEnableTraceEx2 = NULL;
static PFN_OpenTraceW     pfnOpenTraceW = NULL;
static PFN_ProcessTrace   pfnProcessTrace = NULL;
static PFN_CloseTrace     pfnCloseTrace = NULL;

/* 全局状态 */
static volatile BOOL g_Running = FALSE;
static ETW_TRACEHANDLE g_SessionHandle = 0;
static ETW_TRACEHANDLE g_TraceHandle = 0;
static int g_TdhAvailable = 0;
static wchar_t g_SessionName[256] = L"EtwConsumerSession";

/* 当前配置（用于回调中访问） */
static const ETW_CONSUMER_CONFIG* g_pConfig = NULL;

/*
 * 将多字节字符串转换为宽字符串并输出
 * 参数：str - 多字节字符串（UTF-8或ANSI）
 */
static void wprint_mbs(const char* str)
{
    wchar_t wbuf[4096];
    if (!str) return;
    MultiByteToWideChar(CP_UTF8, 0, str, -1, wbuf, 4096);
    wprintf(L"%ls", wbuf);
}

/*
 * 通过PID获取进程名称（宽字符版本）
 * 参数：pid - 进程ID
 *       outName - 输出缓冲区（wchar_t）
 *       nameLen - 缓冲区长度（wchar_t数量）
 */
static void GetProcessNameW(unsigned long pid, wchar_t* outName, size_t nameLen)
{
    HANDLE hSnap;
    PROCESSENTRY32W pe;

    outName[0] = L'\0';

    hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnap == INVALID_HANDLE_VALUE) {
        wcsncpy(outName, L"<unknown>", nameLen - 1);
        return;
    }

    pe.dwSize = sizeof(PROCESSENTRY32W);
    if (Process32FirstW(hSnap, &pe)) {
        do {
            if (pe.th32ProcessID == pid) {
                wcsncpy(outName, pe.szExeFile, nameLen - 1);
                outName[nameLen - 1] = L'\0';
                CloseHandle(hSnap);
                return;
            }
        } while (Process32NextW(hSnap, &pe));
    }

    CloseHandle(hSnap);
    wcsncpy(outName, L"<unknown>", nameLen - 1);
}

/*
 * 通过PID获取进程名称（多字节版本，用于过滤匹配）
 */
static void GetProcessNameA(unsigned long pid, char* outName, size_t nameLen)
{
    wchar_t wname[ETW_MAX_PROC_NAME];
    GetProcessNameW(pid, wname, ETW_MAX_PROC_NAME);
    WideCharToMultiByte(CP_UTF8, 0, wname, -1, outName, (int)nameLen, NULL, NULL);
}

/*
 * 检查进程是否在过滤列表中
 * 如果过滤列表为空，则允许所有进程
 * 返回：1表示允许，0表示过滤
 */
static int IsProcessAllowed(unsigned long pid)
{
    char procName[ETW_MAX_PROC_NAME];
    int i;

    if (!g_pConfig || g_pConfig->filterProcCount <= 0) {
        return 1;
    }

    GetProcessNameA(pid, procName, sizeof(procName));

    for (i = 0; i < g_pConfig->filterProcCount; i++) {
        if (_stricmp(procName, g_pConfig->filterProcs[i]) == 0) {
            return 1;
        }
    }

    return 0;
}

/*
 * 加载TDH动态库和函数
 */
static int LoadTdhFunctions(void)
{
    HMODULE hTdh = LoadLibraryA("tdh.dll");
    if (!hTdh) {
        wprintf(L"Warning: Cannot load tdh.dll\n");
        return 1;
    }

    pfnTdhGetEventInformation = (PFN_TdhGetEventInformation)GetProcAddress(hTdh, "TdhGetEventInformation");
    pfnTdhGetPropertySize     = (PFN_TdhGetPropertySize)GetProcAddress(hTdh, "TdhGetPropertySize");
    pfnTdhGetProperty         = (PFN_TdhGetProperty)GetProcAddress(hTdh, "TdhGetProperty");
    pfnTdhFormatProperty      = (PFN_TdhFormatProperty)GetProcAddress(hTdh, "TdhFormatProperty");
    pfnTdhEnumerateProviders  = (PFN_TdhEnumerateProviders)GetProcAddress(hTdh, "TdhEnumerateProviders");

    if (!pfnTdhGetEventInformation || !pfnTdhGetPropertySize ||
        !pfnTdhGetProperty || !pfnTdhFormatProperty) {
        wprintf(L"Warning: Some TDH functions not available\n");
        return 1;
    }
    return 0;
}

/*
 * 加载ETW API函数
 */
static int LoadEtwFunctions(void)
{
    HMODULE hAdvapi = GetModuleHandleA("advapi32.dll");
    if (!hAdvapi) {
        hAdvapi = LoadLibraryA("advapi32.dll");
    }
    if (!hAdvapi) {
        wprintf(L"Error: Cannot load advapi32.dll\n");
        return 1;
    }

    pfnStartTraceW    = (PFN_StartTraceW)GetProcAddress(hAdvapi, "StartTraceW");
    pfnControlTraceW  = (PFN_ControlTraceW)GetProcAddress(hAdvapi, "ControlTraceW");
    pfnEnableTraceEx2 = (PFN_EnableTraceEx2)GetProcAddress(hAdvapi, "EnableTraceEx2");
    pfnOpenTraceW     = (PFN_OpenTraceW)GetProcAddress(hAdvapi, "OpenTraceW");
    pfnProcessTrace   = (PFN_ProcessTrace)GetProcAddress(hAdvapi, "ProcessTrace");
    pfnCloseTrace     = (PFN_CloseTrace)GetProcAddress(hAdvapi, "CloseTrace");

    if (!pfnStartTraceW || !pfnControlTraceW || !pfnOpenTraceW ||
        !pfnProcessTrace || !pfnCloseTrace) {
        wprintf(L"Error: Some ETW API functions not available\n");
        return 1;
    }
    return 0;
}

/*
 * 通过Provider名称查找GUID
 */
static int FindProviderGuidByName(const char* providerName, ETW_TRACE_GUID* outGuid)
{
    unsigned long bufferSize = 0;
    PPROVIDER_ENUMERATION_INFO pEnumInfo = NULL;
    PTRACE_PROVIDER_INFO pProvider = NULL;
    unsigned long status;
    unsigned long i;
    wchar_t wideName[256];

    if (!pfnTdhEnumerateProviders) {
        wprintf(L"Error: TdhEnumerateProviders not available\n");
        return 1;
    }

    MultiByteToWideChar(CP_UTF8, 0, providerName, -1, wideName, 256);

    /* 第一次调用获取所需缓冲区大小 */
    status = pfnTdhEnumerateProviders(NULL, &bufferSize);
    if (status != ERROR_INSUFFICIENT_BUFFER && bufferSize == 0) {
        wprintf(L"Error: TdhEnumerateProviders failed: %lu\n", status);
        return 1;
    }

    pEnumInfo = (PPROVIDER_ENUMERATION_INFO)malloc(bufferSize);
    if (!pEnumInfo) {
        wprintf(L"Error: Memory allocation failed (%lu bytes)\n", bufferSize);
        return 1;
    }

    /* 第二次调用获取Provider列表 */
    status = pfnTdhEnumerateProviders(pEnumInfo, &bufferSize);
    if (status != ERROR_SUCCESS) {
        wprintf(L"Error: TdhEnumerateProviders failed: %lu\n", status);
        free(pEnumInfo);
        return 1;
    }

    /* 遍历所有Provider，匹配名称 */
    wprintf(L"Found %lu providers, searching for '%hs'...\n",
            pEnumInfo->NumberOfProviders, providerName);

    for (i = 0; i < pEnumInfo->NumberOfProviders; i++) {
        pProvider = &pEnumInfo->TraceProviderInfoArray[i];
        /* ProviderNameOffset是相对于整个PROVIDER_ENUMERATION_INFO缓冲区的偏移 */
        wchar_t* pName = (wchar_t*)((unsigned char*)pEnumInfo + pProvider->ProviderNameOffset);
        if (_wcsicmp(pName, wideName) == 0) {
            *outGuid = pProvider->ProviderGuid;
            free(pEnumInfo);
            return 0;
        }
    }

    wprintf(L"Error: Provider '%hs' not found among %lu providers\n",
            providerName, pEnumInfo->NumberOfProviders);
    wprintf(L"Hint: Use 'logman query providers' to list available providers\n");
    free(pEnumInfo);
    return 1;
}

/*
 * 打印原始用户数据（十六进制转储）
 */
static void PrintRawData(unsigned char* pData, unsigned long dataLen)
{
    unsigned long i;
    if (!pData || dataLen == 0) {
        wprintf(L"  [empty]\n");
        return;
    }
    for (i = 0; i < dataLen; i++) {
        if (i > 0 && i % 16 == 0) wprintf(L"\n  ");
        wprintf(L"%02X ", pData[i]);
    }
    wprintf(L"\n");
}

/*
 * 根据InType获取类型名称
 */
static const wchar_t* GetInTypeNameW(unsigned short inType)
{
    switch (inType) {
        case TDH_INTYPE_NULL:          return L"null";
        case TDH_INTYPE_UNICODESTRING: return L"UnicodeString";
        case TDH_INTYPE_ANSISTRING:    return L"AnsiString";
        case TDH_INTYPE_INT8:          return L"Int8";
        case TDH_INTYPE_UINT8:         return L"UInt8";
        case TDH_INTYPE_INT16:         return L"Int16";
        case TDH_INTYPE_UINT16:        return L"UInt16";
        case TDH_INTYPE_INT32:         return L"Int32";
        case TDH_INTYPE_UINT32:        return L"UInt32";
        case TDH_INTYPE_INT64:         return L"Int64";
        case TDH_INTYPE_UINT64:        return L"UInt64";
        case TDH_INTYPE_FLOAT:         return L"Float";
        case TDH_INTYPE_DOUBLE:        return L"Double";
        case TDH_INTYPE_BOOLEAN:       return L"Boolean";
        case TDH_INTYPE_BINARY:        return L"Binary";
        case TDH_INTYPE_GUID:          return L"GUID";
        case TDH_INTYPE_POINTER:       return L"Pointer";
        case TDH_INTYPE_FILETIME:      return L"FileTime";
        case TDH_INTYPE_SYSTEMTIME:    return L"SystemTime";
        case TDH_INTYPE_SID:           return L"SID";
        case TDH_INTYPE_HEXINT32:      return L"HexInt32";
        case TDH_INTYPE_HEXINT64:      return L"HexInt64";
        default:                       return L"Unknown";
    }
}

/*
 * 使用TDH API格式化并打印单个属性值
 */
static void PrintPropertyWithTdh(PETW_EVENT_RECORD pEvent, PTDH_TRACE_EVENT_INFO pInfo,
                                  unsigned short propIndex)
{
    PTDH_PROPERTY_INFO pProp = &pInfo->EventPropertyInfoArray[propIndex];
    wchar_t* propName = (wchar_t*)((unsigned char*)pInfo + pProp->NameOffset);
    TDH_PROPERTY_DATA_DESCRIPTOR desc;
    unsigned long propSize = 0;
    unsigned long status;
    unsigned char* propBuffer = NULL;
    unsigned short consumed = 0;
    unsigned long formattedLen = MAX_PROP_VALUE;
    wchar_t formattedValue[MAX_PROP_VALUE];

    desc.PropertyName = (unsigned long long)(ULONG_PTR)propName;
    desc.ArrayIndex = 0;
    desc.Reserved = 0;

    status = pfnTdhGetPropertySize(pEvent, 0, NULL, 1, &desc, &propSize);
    if (status != ERROR_SUCCESS || propSize == 0) {
        wprintf(L"  %ls: [size error: %lu]\n", propName, status);
        return;
    }

    propBuffer = (unsigned char*)malloc(propSize);
    if (!propBuffer) {
        wprintf(L"  %ls: [alloc error]\n", propName);
        return;
    }

    status = pfnTdhGetProperty(pEvent, 0, NULL, 1, &desc, propSize, propBuffer);
    if (status != ERROR_SUCCESS) {
        wprintf(L"  %ls: [get error: %lu]\n", propName, status);
        free(propBuffer);
        return;
    }

    status = pfnTdhFormatProperty(
        pInfo, NULL,
        (unsigned long)sizeof(void*),
        pProp->nonStructType.InType,
        pProp->nonStructType.OutType,
        (unsigned short)propSize,
        (unsigned short)propSize,
        propBuffer,
        &formattedLen,
        formattedValue,
        &consumed
    );

    if (status == ERROR_SUCCESS) {
        wprintf(L"  %ls: %ls\n", propName, formattedValue);
    } else {
        wprintf(L"  %ls: [raw, type=%ls, %lu bytes]\n    ",
                propName, GetInTypeNameW(pProp->nonStructType.InType), propSize);
        PrintRawData(propBuffer, propSize);
    }

    free(propBuffer);
}

/*
 * ETW事件回调函数
 */
static void WINAPI EventCallback(PETW_EVENT_RECORD pEvent)
{
    unsigned long status;
    PTDH_TRACE_EVENT_INFO pInfo = NULL;
    unsigned long bufferSize = 0;
    FILETIME ft;
    SYSTEMTIME st;
    unsigned short i;
    wchar_t procName[ETW_MAX_PROC_NAME];

    if (!g_Running) return;

    /* 进程过滤 */
    if (!IsProcessAllowed(pEvent->EventHeader.ProcessId)) {
        return;
    }

    /* 获取进程名称 */
    GetProcessNameW(pEvent->EventHeader.ProcessId, procName, ETW_MAX_PROC_NAME);

    /* 转换时间戳 */
    ft.dwLowDateTime  = (unsigned long)(pEvent->EventHeader.TimeStamp.QuadPart & 0xFFFFFFFF);
    ft.dwHighDateTime = (unsigned long)(pEvent->EventHeader.TimeStamp.QuadPart >> 32);
    FileTimeToSystemTime(&ft, &st);

    /* 打印事件头信息 */
    wprintf(L"\n========================================\n");
    wprintf(L"Event ID      : %u\n", pEvent->EventHeader.EventDescriptor.Id);
    wprintf(L"Version       : %u\n", pEvent->EventHeader.EventDescriptor.Version);
    wprintf(L"Level         : %u\n", pEvent->EventHeader.EventDescriptor.Level);
    wprintf(L"Opcode        : %u\n", pEvent->EventHeader.EventDescriptor.Opcode);
    wprintf(L"Task          : %u\n", pEvent->EventHeader.EventDescriptor.Task);
    wprintf(L"Keyword       : 0x%I64X\n", pEvent->EventHeader.EventDescriptor.Keyword);
    wprintf(L"Time          : %04d-%02d-%02d %02d:%02d:%02d.%03d\n",
            st.wYear, st.wMonth, st.wDay,
            st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    wprintf(L"Process ID    : %lu\n", pEvent->EventHeader.ProcessId);
    wprintf(L"Process Name  : %ls\n", procName);
    wprintf(L"Thread ID     : %lu\n", pEvent->EventHeader.ThreadId);
    wprintf(L"Provider      : {%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}\n",
            pEvent->EventHeader.ProviderId.Data1,
            pEvent->EventHeader.ProviderId.Data2,
            pEvent->EventHeader.ProviderId.Data3,
            pEvent->EventHeader.ProviderId.Data4[0],
            pEvent->EventHeader.ProviderId.Data4[1],
            pEvent->EventHeader.ProviderId.Data4[2],
            pEvent->EventHeader.ProviderId.Data4[3],
            pEvent->EventHeader.ProviderId.Data4[4],
            pEvent->EventHeader.ProviderId.Data4[5],
            pEvent->EventHeader.ProviderId.Data4[6],
            pEvent->EventHeader.ProviderId.Data4[7]);

    if (g_TdhAvailable) {
        status = pfnTdhGetEventInformation(pEvent, 0, NULL, pInfo, &bufferSize);
        if (status == ERROR_INSUFFICIENT_BUFFER) {
            pInfo = (PTDH_TRACE_EVENT_INFO)malloc(bufferSize);
            if (pInfo) {
                status = pfnTdhGetEventInformation(pEvent, 0, NULL, pInfo, &bufferSize);
            }
        }

        if (status == ERROR_SUCCESS && pInfo) {
            if (pInfo->EventMessageOffset > 0) {
                wprintf(L"Message       : %ls\n",
                        (const wchar_t*)((unsigned char*)pInfo + pInfo->EventMessageOffset));
            }
            if (pInfo->ProviderNameOffset > 0) {
                wprintf(L"Provider Name : %ls\n",
                        (const wchar_t*)((unsigned char*)pInfo + pInfo->ProviderNameOffset));
            }

            if (pInfo->TopLevelPropertyCount > 0) {
                wprintf(L"\n--- Event Properties ---\n");
                for (i = 0; i < (unsigned short)pInfo->TopLevelPropertyCount; i++) {
                    PrintPropertyWithTdh(pEvent, pInfo, i);
                }
            } else {
                wprintf(L"  [No properties]\n");
            }

            free(pInfo);
        } else {
            wprintf(L"  [TdhGetEventInformation failed: %lu]\n", status);
            wprintf(L"\n--- Raw Data ---\n");
            PrintRawData((unsigned char*)pEvent->UserData, pEvent->UserDataLength);
        }
    } else {
        wprintf(L"\n--- Raw Data ---\n");
        PrintRawData((unsigned char*)pEvent->UserData, pEvent->UserDataLength);
    }

    wprintf(L"========================================\n");
}

/*
 * 初始化ETW消费引擎
 */
int EtwCoreInit(void)
{
    /* 设置控制台输出编码为UTF-8 */
    SetConsoleOutputCP(CP_UTF8);

    if (LoadEtwFunctions() != 0) {
        wprintf(L"Error: Failed to load ETW API\n");
        return 1;
    }

    g_TdhAvailable = (LoadTdhFunctions() == 0);
    if (g_TdhAvailable) {
        wprintf(L"TDH API loaded: field names and values will be displayed\n");
    } else {
        wprintf(L"TDH API not available: raw data will be displayed\n");
    }

    return 0;
}

/*
 * 启动ETW事件消费
 */
int EtwCoreStart(const ETW_CONSUMER_CONFIG* config)
{
    unsigned long status;
    ETW_TRACE_GUID providerGuid;
    ETW_EVENT_TRACE_LOGFILEW logFile;
    ETW_EVENT_TRACE_PROPERTIES* pProps = NULL;
    unsigned long propsSize;

    if (!config || !config->providerName) {
        wprintf(L"Error: Invalid config\n");
        return 1;
    }

    g_pConfig = config;

    /* 打印过滤信息 */
    if (config->filterProcCount > 0) {
        int i;
        wprintf(L"Process filter: ");
        for (i = 0; i < config->filterProcCount; i++) {
            if (i > 0) wprintf(L", ");
            wprint_mbs(config->filterProcs[i]);
        }
        wprintf(L"\n");
    } else {
        wprintf(L"Process filter: none (all processes)\n");
    }

    /* 查找Provider GUID */
    wprintf(L"Provider: ");
    wprint_mbs(config->providerName);
    wprintf(L"\n");

    if (FindProviderGuidByName(config->providerName, &providerGuid) != 0) {
        return 1;
    }
    wprintf(L"Provider GUID: {%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}\n",
            providerGuid.Data1, providerGuid.Data2, providerGuid.Data3,
            providerGuid.Data4[0], providerGuid.Data4[1],
            providerGuid.Data4[2], providerGuid.Data4[3],
            providerGuid.Data4[4], providerGuid.Data4[5],
            providerGuid.Data4[6], providerGuid.Data4[7]);

    /* 分配session属性 */
    propsSize = sizeof(ETW_EVENT_TRACE_PROPERTIES) + MAX_SESSION_NAME * sizeof(wchar_t);
    pProps = (ETW_EVENT_TRACE_PROPERTIES*)malloc(propsSize);
    if (!pProps) {
        wprintf(L"Error: Memory allocation failed\n");
        return 1;
    }
    ZeroMemory(pProps, propsSize);

    pProps->Wnode.BufferSize = propsSize;
    pProps->Wnode.Flags = ETW_WNODE_FLAG_TRACED_GUID;
    pProps->Wnode.ClientContext = 1;
    pProps->Wnode.Guid = providerGuid;
    pProps->LogFileMode = ETW_EVENT_TRACE_REAL_TIME_MODE;
    pProps->LoggerNameOffset = sizeof(ETW_EVENT_TRACE_PROPERTIES);
    wcscpy_s((wchar_t*)((char*)pProps + pProps->LoggerNameOffset),
             MAX_SESSION_NAME, g_SessionName);

    /* 创建ETW session */
    g_Running = TRUE;
    status = pfnStartTraceW(&g_SessionHandle, g_SessionName, pProps);
    if (status == ERROR_ALREADY_EXISTS) {
        pfnControlTraceW(0, g_SessionName, pProps, ETW_EVENT_TRACE_CONTROL_STOP);
        ZeroMemory(pProps, propsSize);
        pProps->Wnode.BufferSize = propsSize;
        pProps->Wnode.Flags = ETW_WNODE_FLAG_TRACED_GUID;
        pProps->Wnode.ClientContext = 1;
        pProps->Wnode.Guid = providerGuid;
        pProps->LogFileMode = ETW_EVENT_TRACE_REAL_TIME_MODE;
        pProps->LoggerNameOffset = sizeof(ETW_EVENT_TRACE_PROPERTIES);
        wcscpy_s((wchar_t*)((char*)pProps + pProps->LoggerNameOffset),
                 MAX_SESSION_NAME, g_SessionName);
        status = pfnStartTraceW(&g_SessionHandle, g_SessionName, pProps);
    }

    if (status != ERROR_SUCCESS) {
        wprintf(L"Error: StartTrace failed: %lu\n", status);
        free(pProps);
        g_Running = FALSE;
        return 1;
    }
    wprintf(L"ETW session created\n");

    /* 启用provider */
    if (pfnEnableTraceEx2) {
        status = pfnEnableTraceEx2(g_SessionHandle, &providerGuid,
                                   ETW_EVENT_CONTROL_CODE_ENABLE_PROVIDER,
                                   ETW_TRACE_LEVEL_VERBOSE, 0, 0, 0, NULL);
    } else {
        typedef unsigned long (WINAPI *PFN_EnableTrace)(
            unsigned long, unsigned long, unsigned long,
            const ETW_TRACE_GUID*, ETW_TRACEHANDLE);
        PFN_EnableTrace pfnEnableTrace = (PFN_EnableTrace)
            GetProcAddress(GetModuleHandleA("advapi32.dll"), "EnableTrace");
        if (pfnEnableTrace) {
            status = pfnEnableTrace(1, 0, ETW_TRACE_LEVEL_VERBOSE,
                                    &providerGuid, g_SessionHandle);
        } else {
            wprintf(L"Error: No EnableTrace function available\n");
            pfnControlTraceW(g_SessionHandle, NULL, pProps, ETW_EVENT_TRACE_CONTROL_STOP);
            free(pProps);
            g_Running = FALSE;
            return 1;
        }
    }

    if (status != ERROR_SUCCESS) {
        wprintf(L"Error: EnableTrace failed: %lu\n", status);
        pfnControlTraceW(g_SessionHandle, NULL, pProps, ETW_EVENT_TRACE_CONTROL_STOP);
        free(pProps);
        g_Running = FALSE;
        return 1;
    }

    wprintf(L"Provider enabled. Waiting for events... (Press Ctrl+C to stop)\n");

    /* 打开trace */
    ZeroMemory(&logFile, sizeof(ETW_EVENT_TRACE_LOGFILEW));
    logFile.LoggerName = g_SessionName;
    logFile.ProcessTraceMode = ETW_PROCESS_TRACE_MODE_REAL_TIME | ETW_PROCESS_TRACE_MODE_EVENT_RECORD;
    logFile.EventRecordCallback = EventCallback;

    g_TraceHandle = pfnOpenTraceW(&logFile);
    if (g_TraceHandle == ETW_INVALID_PROCESSTRACE_HANDLE) {
        wprintf(L"Error: OpenTrace failed: %lu\n", GetLastError());
        pfnControlTraceW(g_SessionHandle, g_SessionName, pProps, ETW_EVENT_TRACE_CONTROL_STOP);
        free(pProps);
        g_Running = FALSE;
        g_TraceHandle = 0;
        return 1;
    }

    /* 处理事件（阻塞） */
    status = pfnProcessTrace(&g_TraceHandle, 1, NULL, NULL);
    if (status != ERROR_SUCCESS && status != ERROR_CANCELLED) {
        wprintf(L"Error: ProcessTrace failed: %lu\n", status);
    }

    /* 清理 */
    pfnCloseTrace(g_TraceHandle);
    g_TraceHandle = 0;
    pfnControlTraceW(g_SessionHandle, g_SessionName, pProps, ETW_EVENT_TRACE_CONTROL_STOP);
    free(pProps);
    g_Running = FALSE;
    g_pConfig = NULL;

    wprintf(L"ETW consumer stopped.\n");
    return 0;
}

/*
 * 停止ETW事件消费
 */
void EtwCoreStop(void)
{
    g_Running = FALSE;
    /* 停止ETW session，这会使ProcessTrace返回 */
    if (g_SessionHandle != 0) {
        pfnControlTraceW(g_SessionHandle, g_SessionName, NULL, ETW_EVENT_TRACE_CONTROL_STOP);
    }
}

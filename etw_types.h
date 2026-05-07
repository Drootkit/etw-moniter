/*
 * ETW类型定义头文件
 * 使用Windows SDK真实头文件，确保结构体布局完全正确
 * 通过typedef别名保持代码兼容性
 */

#ifndef ETW_TYPES_H
#define ETW_TYPES_H

#include <windows.h>

/*
 * 使用Windows SDK真实ETW/TDH头文件
 * 这些头文件由MSVC的Windows SDK提供，确保所有结构体大小和偏移正确
 */
#include <evntrace.h>   /* EVENT_TRACE_LOGFILEW, StartTrace, ControlTrace, OpenTrace, ProcessTrace, CloseTrace */
#include <tdh.h>        /* TdhGetEventInformation, TdhGetProperty, TdhFormatProperty, TdhEnumerateProviders */
#include <evntprov.h>   /* EVENT_DESCRIPTOR, EVENT_HEADER, EVENT_RECORD */

#pragma comment(lib, "tdh.lib")
#pragma comment(lib, "advapi32.lib")

/*
 * 为保持代码兼容性，定义类型别名
 * 将自定义类型名映射到Windows SDK真实类型
 */

/* GUID类型别名 */
typedef GUID                    ETW_TRACE_GUID;

/* 事件描述符和头类型别名 */
typedef EVENT_DESCRIPTOR        ETW_EVENT_DESCRIPTOR;
typedef EVENT_HEADER            ETW_EVENT_HEADER;
typedef EVENT_RECORD            ETW_EVENT_RECORD;
typedef PEVENT_RECORD           PETW_EVENT_RECORD;

/* 事件回调类型别名 */
typedef PEVENT_RECORD_CALLBACK  PETW_EVENT_RECORD_CALLBACK;

/* 事件跟踪日志文件类型别名 */
typedef EVENT_TRACE_LOGFILEW    ETW_EVENT_TRACE_LOGFILEW;
typedef PEVENT_TRACE_LOGFILEW   PETW_EVENT_TRACE_LOGFILEW;

/* 事件跟踪属性类型别名 */
typedef EVENT_TRACE_PROPERTIES  ETW_EVENT_TRACE_PROPERTIES;
typedef PEVENT_TRACE_PROPERTIES PETW_EVENT_TRACE_PROPERTIES;

/* WNODE头类型别名 */
typedef WNODE_HEADER            ETW_WNODE_HEADER;

/* 跟踪句柄类型别名 */
typedef TRACEHANDLE             ETW_TRACEHANDLE;
typedef TRACEHANDLE*            PETW_TRACEHANDLE;

/*
 * TDH类型别名
 * SDK中的真实类型名：
 *   EVENT_PROPERTY_INFO    (属性信息)
 *   TRACE_EVENT_INFO       (事件信息)
 *   PROPERTY_DATA_DESCRIPTOR (属性数据描述符)
 *   TRACE_PROVIDER_INFO    (Provider信息)
 *   PROVIDER_ENUMERATION_INFO (Provider枚举信息)
 *   EVENT_MAP_INFO         (映射信息)
 */
typedef EVENT_PROPERTY_INFO         TDH_PROPERTY_INFO;
typedef PEVENT_PROPERTY_INFO        PTDH_PROPERTY_INFO;
typedef TRACE_EVENT_INFO            TDH_TRACE_EVENT_INFO;
typedef PTRACE_EVENT_INFO           PTDH_TRACE_EVENT_INFO;
typedef PROPERTY_DATA_DESCRIPTOR    TDH_PROPERTY_DATA_DESCRIPTOR;
typedef PPROPERTY_DATA_DESCRIPTOR   PTDH_PROPERTY_DATA_DESCRIPTOR;
typedef TRACE_PROVIDER_INFO         TDH_PROVIDER_INFO;
typedef PTRACE_PROVIDER_INFO        PTDH_PROVIDER_INFO;
typedef PEVENT_MAP_INFO             PTDH_MAP_INFO;

/* PROVIDER_ENUMERATION_INFO在SDK中已定义，无需别名 */

/*
 * 常量定义（确保可用）
 */
#ifndef ETW_EVENT_TRACE_REAL_TIME_MODE
#define ETW_EVENT_TRACE_REAL_TIME_MODE      EVENT_TRACE_REAL_TIME_MODE
#endif

#ifndef ETW_EVENT_TRACE_CONTROL_STOP
#define ETW_EVENT_TRACE_CONTROL_STOP        EVENT_TRACE_CONTROL_STOP
#endif

#ifndef ETW_WNODE_FLAG_TRACED_GUID
#define ETW_WNODE_FLAG_TRACED_GUID          WNODE_FLAG_TRACED_GUID
#endif

#ifndef ETW_EVENT_CONTROL_CODE_ENABLE_PROVIDER
#define ETW_EVENT_CONTROL_CODE_ENABLE_PROVIDER  EVENT_CONTROL_CODE_ENABLE_PROVIDER
#endif

#ifndef ETW_TRACE_LEVEL_VERBOSE
#define ETW_TRACE_LEVEL_VERBOSE             TRACE_LEVEL_VERBOSE
#endif

/* ProcessTraceMode使用的标志 */
#define ETW_PROCESS_TRACE_MODE_REAL_TIME    PROCESS_TRACE_MODE_REAL_TIME
#define ETW_PROCESS_TRACE_MODE_EVENT_RECORD PROCESS_TRACE_MODE_EVENT_RECORD

/* 无效句柄 */
#define ETW_INVALID_PROCESSTRACE_HANDLE     INVALID_PROCESSTRACE_HANDLE

/*
 * TDH InType常量（如果SDK未定义则定义）
 */
#ifndef TDH_INTYPE_NULL
#define TDH_INTYPE_NULL           0
#define TDH_INTYPE_UNICODESTRING  1
#define TDH_INTYPE_ANSISTRING     2
#define TDH_INTYPE_INT8           3
#define TDH_INTYPE_UINT8          4
#define TDH_INTYPE_INT16          5
#define TDH_INTYPE_UINT16         6
#define TDH_INTYPE_INT32          7
#define TDH_INTYPE_UINT32         8
#define TDH_INTYPE_INT64          9
#define TDH_INTYPE_UINT64         10
#define TDH_INTYPE_FLOAT          11
#define TDH_INTYPE_DOUBLE         12
#define TDH_INTYPE_BOOLEAN        13
#define TDH_INTYPE_BINARY         14
#define TDH_INTYPE_GUID           15
#define TDH_INTYPE_POINTER        16
#define TDH_INTYPE_FILETIME       17
#define TDH_INTYPE_SYSTEMTIME     18
#define TDH_INTYPE_SID            19
#define TDH_INTYPE_HEXINT32       20
#define TDH_INTYPE_HEXINT64       21
#endif

/*
 * TDH函数指针类型定义
 * 用于动态加载tdh.dll中的函数
 * 签名与SDK tdh.h中的声明一致
 */
typedef unsigned long (WINAPI *PFN_TdhGetEventInformation)(
    PEVENT_RECORD Event,
    unsigned long TdhContextCount,
    PTDH_CONTEXT TdhContext,
    PTRACE_EVENT_INFO Buffer,
    unsigned long* BufferSize);

typedef unsigned long (WINAPI *PFN_TdhGetPropertySize)(
    PEVENT_RECORD Event,
    unsigned long TdhContextCount,
    PTDH_CONTEXT TdhContext,
    unsigned long PropertyCount,
    PPROPERTY_DATA_DESCRIPTOR PropertyData,
    unsigned long* PropertySize);

typedef unsigned long (WINAPI *PFN_TdhGetProperty)(
    PEVENT_RECORD Event,
    unsigned long TdhContextCount,
    PTDH_CONTEXT TdhContext,
    unsigned long PropertyCount,
    PPROPERTY_DATA_DESCRIPTOR PropertyData,
    unsigned long BufferSize,
    unsigned char* Buffer);

/*
 * TdhFormatProperty签名（与SDK一致）：
 *   EventInfo    - TRACE_EVENT_INFO指针
 *   MapInfo      - EVENT_MAP_INFO指针（可选）
 *   PointerSize  - 指针大小（ULONG，x64为8）
 *   InType       - 输入类型
 *   OutType      - 输出类型
 *   ArraySize    - 数组大小
 *   UserDataLength - 用户数据长度
 *   UserData     - 用户数据缓冲区
 *   BufferSize   - 输出缓冲区大小（输入/输出）
 *   Buffer       - 输出缓冲区（wchar_t*）
 *   UserDataConsumed - 消费的用户数据大小
 */
typedef unsigned long (WINAPI *PFN_TdhFormatProperty)(
    PTRACE_EVENT_INFO EventInfo,
    PEVENT_MAP_INFO MapInfo,
    unsigned long PointerSize,
    unsigned short InType,
    unsigned short OutType,
    unsigned short ArraySize,
    unsigned short UserDataLength,
    unsigned char* UserData,
    unsigned long* BufferSize,
    wchar_t* Buffer,
    unsigned short* UserDataConsumed);

typedef unsigned long (WINAPI *PFN_TdhEnumerateProviders)(
    PPROVIDER_ENUMERATION_INFO Buffer,
    unsigned long* BufferSize);

/*
 * ETW API函数指针类型定义
 * 用于动态加载advapi32.dll中的函数
 */
typedef unsigned long (WINAPI *PFN_StartTraceW)(
    TRACEHANDLE* SessionHandle,
    const wchar_t* SessionName,
    PEVENT_TRACE_PROPERTIES Properties);

typedef unsigned long (WINAPI *PFN_ControlTraceW)(
    TRACEHANDLE SessionHandle,
    const wchar_t* SessionName,
    PEVENT_TRACE_PROPERTIES Properties,
    unsigned long ControlCode);

typedef unsigned long (WINAPI *PFN_EnableTraceEx2)(
    TRACEHANDLE SessionHandle,
    const GUID* ProviderId,
    unsigned long ControlCode,
    unsigned char Level,
    unsigned long long MatchAnyKeyword,
    unsigned long long MatchAllKeyword,
    unsigned long Timeout,
    PENABLE_TRACE_PARAMETERS EnableParameters);

typedef TRACEHANDLE (WINAPI *PFN_OpenTraceW)(
    PEVENT_TRACE_LOGFILEW Logfile);

typedef unsigned long (WINAPI *PFN_ProcessTrace)(
    TRACEHANDLE* HandleArray,
    unsigned long HandleCount,
    LPFILETIME StartTime,
    LPFILETIME EndTime);

typedef unsigned long (WINAPI *PFN_CloseTrace)(
    TRACEHANDLE TraceHandle);

#endif /* ETW_TYPES_H */

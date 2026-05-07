# ETW Event Consumer Tool

## 项目功能

ETW事件消费工具，用于实时监听并打印Windows ETW（Event Tracing for Windows）事件的所有字段内容。支持通过进程名称过滤事件，仅输出指定进程产生的ETW事件。

提供两种使用方式：
- **EXE**：命令行工具，直接运行
- **DLL**：导出函数，供其他应用程序集成调用

## 使用方法

### EXE模式

```cmd
etw_consumer.exe <ProviderName> [-p proc1.exe,proc2.exe,...]
```

参数说明：
- `ProviderName`：ETW Provider名称（必选）
- `-p proc1.exe,...`：按进程名过滤（可选，最多5个进程，逗号分隔）

示例：

```cmd
# 监听所有进程的.NET Runtime事件
etw_consumer.exe Microsoft-Windows-DotNETRuntime

# 仅监听dotnet.exe和myapp.exe的.NET Runtime事件
etw_consumer.exe Microsoft-Windows-DotNETRuntime -p dotnet.exe,myapp.exe

# 监听安全审计事件
etw_consumer.exe Microsoft-Windows-Security-Auditing
```

查看系统中所有可用的ETW Provider：

```cmd
logman query providers
```

按 `Ctrl+C` 停止事件消费。

> 注意：需要以管理员权限运行。

### DLL模式

DLL提供以下导出函数：

```c
// 启动ETW事件消费（非阻塞，在内部线程中运行）
// providerName: ETW Provider名称
// filterProcList: 过滤进程名数组（最多5个），传NULL表示不过滤
// filterProcCount: 过滤进程数量，0表示不过滤
int EtwConsumerStart(const char* providerName,
                     const char filterProcList[][260],
                     int filterProcCount);

// 停止ETW事件消费
int EtwConsumerStop(void);

// 检查消费是否正在运行
int EtwConsumerIsRunning(void);
```

C/C++调用示例：

```c
#include <windows.h>

typedef int (*PFN_EtwConsumerStart)(const char*, const char[][260], int);
typedef int (*PFN_EtwConsumerStop)(void);

int main(void)
{
    HMODULE hDll = LoadLibraryA("etw_consumer.dll");
    PFN_EtwConsumerStart pfnStart = (PFN_EtwConsumerStart)GetProcAddress(hDll, "EtwConsumerStart");
    PFN_EtwConsumerStop pfnStop = (PFN_EtwConsumerStop)GetProcAddress(hDll, "EtwConsumerStop");

    // 启动消费，过滤dotnet.exe
    const char procs[1][260] = {"dotnet.exe"};
    pfnStart("Microsoft-Windows-DotNETRuntime", procs, 1);

    // ... 其他业务逻辑 ...

    pfnStop();
    FreeLibrary(hDll);
    return 0;
}
```

## 输出内容

每个ETW事件会打印以下信息：

| 字段 | 说明 |
|------|------|
| Event ID | 事件标识符 |
| Version | 事件版本 |
| Level | 事件级别 |
| Opcode | 操作码 |
| Task | 任务标识 |
| Keyword | 关键字掩码 |
| Time | 事件时间戳 |
| Process ID | 进程ID |
| Process Name | 进程名称 |
| Thread ID | 线程ID |
| Provider | Provider GUID |
| Provider Name | Provider名称 |
| Message | 事件消息 |
| Event Properties | 所有属性字段的名称和格式化后的值 |

## 技术实现

### Provider名称查找

Provider名称到GUID的转换通过 `TdhEnumerateProviders` API实现。该函数枚举系统中所有已注册的ETW Provider，工具遍历结果按名称匹配获取对应的GUID。

### ETW会话管理

- `StartTraceW`：创建实时ETW会话
- `EnableTraceEx2`：通过GUID启用指定Provider
- `ControlTraceW`：停止ETW会话

### 事件消费

- `OpenTraceW`：打开ETW会话进行实时消费
- `ProcessTrace`：阻塞式处理事件流

### 事件字段解析

- `TdhGetEventInformation`：获取事件元数据（字段名称、类型等）
- `TdhGetProperty`：提取单个属性的原始数据
- `TdhFormatProperty`：将属性数据格式化为可读字符串

若TDH API不可用，工具会回退到输出原始十六进制数据。

### 进程过滤

通过 `CreateToolhelp32Snapshot` + `Process32FirstW`/`Process32NextW` 枚举系统进程，根据PID查找进程名称，与用户指定的过滤列表进行匹配。

### API加载方式

所有ETW和TDH API函数均通过 `LoadLibrary` / `GetProcAddress` 动态加载，不依赖编译时的头文件版本，兼容不同Windows版本和编译器环境。

## 项目结构

```
src/
├── etw_types.h          # ETW和TDH类型定义
├── etw_core.h           # 核心功能头文件
├── etw_core.c           # 核心功能实现（事件消费、进程过滤、字段解析）
├── etw_consumer.c       # EXE入口（命令行参数解析）
├── etw_consumer_dll.c   # DLL入口（导出函数实现）
├── etw_consumer.def     # DLL导出定义
├── build.bat            # 编译脚本
└── readme.md            # 本文件
```

## 编译环境

### 系统要求

- Windows 10 或更高版本
- Visual Studio 2017 或更高版本（需安装"使用C++的桌面开发"工作负载）

### 编译步骤

在 `src` 目录下执行：

```cmd
build.bat
```

脚本会自动完成以下操作：

1. 通过 `vswhere.exe` 定位Visual Studio安装路径
2. 调用 `vcvarsall.bat x64` 初始化编译环境
3. 使用MSVC编译器编译EXE：`etw_consumer.exe`
4. 使用MSVC编译器编译DLL：`etw_consumer.dll` + `etw_consumer.lib`

### 清理构建产物

```cmd
build.bat clean
```

清理所有编译生成的文件，包括：

| 文件 | 说明 |
|------|------|
| `etw_consumer.exe` | EXE二进制 |
| `etw_consumer.dll` | DLL二进制 |
| `etw_consumer.lib` | EXE导入库 |
| `etw_consumer.exp` | EXE导出文件 |
| `etw_consumer_dll.lib` | DLL导入库 |
| `etw_consumer_dll.exp` | DLL导出文件 |
| `*.obj` | 编译中间目标文件 |
| `*.pdb` | 调试符号文件 |
| `*.ilk` | 增量链接文件 |

> 注意：`etw_consumer.def` 是源文件，不会被清理。

### 手动编译

在Visual Studio Developer Command Prompt中执行：

```cmd
# 编译EXE
cl /W4 /EHsc etw_consumer.c etw_core.c /link tdh.lib advapi32.lib

# 编译DLL
cl /W4 /EHsc /LD etw_consumer_dll.c etw_core.c /link tdh.lib advapi32.lib /DEF:etw_consumer.def
```

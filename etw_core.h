/*
 * ETW核心功能头文件
 * 提供ETW事件消费的核心功能接口
 */

#ifndef ETW_CORE_H
#define ETW_CORE_H

#include "etw_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 最大过滤进程数量 */
#define ETW_MAX_FILTER_PROCS  5
/* 进程名最大长度 */
#define ETW_MAX_PROC_NAME     260

/*
 * ETW消费配置结构体
 */
typedef struct _ETW_CONSUMER_CONFIG {
    const char* providerName;                           /* Provider名称 */
    char        filterProcs[ETW_MAX_FILTER_PROCS][ETW_MAX_PROC_NAME]; /* 过滤进程名列表 */
    int         filterProcCount;                        /* 过滤进程数量，0表示不过滤 */
} ETW_CONSUMER_CONFIG;

/*
 * 初始化ETW消费引擎
 * 加载ETW和TDH API函数
 * 返回：成功返回0，失败返回非0
 */
int EtwCoreInit(void);

/*
 * 启动ETW事件消费
 * 根据配置创建ETW会话，启用Provider，开始消费事件
 * 该函数会阻塞直到调用EtwCoreStop()
 * 参数：config - 消费配置
 * 返回：成功返回0，失败返回非0
 */
int EtwCoreStart(const ETW_CONSUMER_CONFIG* config);

/*
 * 停止ETW事件消费
 */
void EtwCoreStop(void);

#ifdef __cplusplus
}
#endif

#endif /* ETW_CORE_H */

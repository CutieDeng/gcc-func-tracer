/*
 * default_filter.c - 默认决策库实现
 *
 * 默认追踪所有用户定义的函数
 * 用户可以编写自己的实现来替换
 */

#include "trace_filter.h"
#include <string.h>

int trace_should_instrument(const char* func_name,
                            const char* file_name,
                            int line)
{
    (void)file_name;
    (void)line;

    /* 排除编译器/运行时内部函数 */
    if (func_name[0] == '_' && func_name[1] == '_')
        return 0;

    /* 默认追踪所有其他函数 */
    return 1;
}

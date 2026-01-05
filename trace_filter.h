/*
 * trace_filter.h - 编译期决策函数接口
 *
 * 用户可以实现自己的 .so 库来覆盖默认行为
 * 插件通过 -fplugin-arg-func_tracer-filter=./my_filter.so 加载
 */

#ifndef TRACE_FILTER_H
#define TRACE_FILTER_H

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 决定是否追踪某个函数（编译期调用）
 *
 * @param func_name  函数的完整名称（非 mangled）
 * @param file_name  函数所在的源文件路径
 * @param line       函数定义的行号
 * @return           1 = 追踪, 0 = 不追踪
 */
int trace_should_instrument(const char* func_name,
                            const char* file_name,
                            int line);

#ifdef __cplusplus
}
#endif

#endif /* TRACE_FILTER_H */

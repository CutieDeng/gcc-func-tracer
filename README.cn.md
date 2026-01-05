# func-tracer 函数追踪器

一个 GCC 插件，自动在函数入口/出口插入追踪输出。

## 功能

- 向 stderr 打印 `enter <函数名>` / `leave <函数名>`
- 根据调用深度动态缩进
- 完整函数签名（命名空间、类名、参数类型）
- 异常安全：异常抛出时也会打印 `leave`
- 编译期过滤：可替换的决策库
- 跨平台：macOS 和 Linux

## 构建

依赖：GCC 14/15、Racket（用于生成 Makefile）

```bash
# 生成 Makefile
racket build-makefile.rkt

# 构建
make

# 测试
make test
```

## 使用

```bash
# 基本用法
gcc -fplugin=./out/func_tracer.dylib mycode.c -o mycode

# 使用自定义过滤器
gcc -fplugin=./out/func_tracer.dylib \
    -fplugin-arg-func_tracer-filter=./my_filter.so \
    mycode.c -o mycode
```

## 输出示例

```
enter main
  enter foo(int)
    enter bar()
    leave bar()
  leave foo(int)
leave main
```

## 自定义过滤器

创建共享库，实现以下接口：

```c
// 返回 1 追踪，返回 0 跳过
int trace_should_instrument(const char* func_name,
                            const char* file_name,
                            int line);
```

## 许可证

GPL 兼容（GCC 插件要求）

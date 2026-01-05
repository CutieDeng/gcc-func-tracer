/*
 * test.c - C 语言测试用例
 */

#include <stdio.h>

void bar(void)
{
    printf("  in bar()\n");
}

void foo(int x)
{
    printf("  in foo(%d)\n", x);
    bar();
}

int main(void)
{
    printf("  in main()\n");
    foo(42);
    return 0;
}

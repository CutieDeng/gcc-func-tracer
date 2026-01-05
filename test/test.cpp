/*
 * test.cpp - C++ 测试用例（含异常）
 */

#include <cstdio>
#include <stdexcept>

namespace MyApp {

class Calculator {
public:
    int divide(int a, int b)
    {
        printf("  in divide(%d, %d)\n", a, b);
        if (b == 0)
            throw std::runtime_error("division by zero");
        return a / b;
    }

    int add(int a, int b)
    {
        printf("  in add(%d, %d)\n", a, b);
        return a + b;
    }
};

void test_normal()
{
    printf("  in test_normal()\n");
    Calculator calc;
    int result = calc.add(1, 2);
    printf("  result = %d\n", result);
}

void test_exception()
{
    printf("  in test_exception()\n");
    Calculator calc;
    try {
        calc.divide(10, 0);
    } catch (const std::exception& e) {
        printf("  caught: %s\n", e.what());
    }
}

} // namespace MyApp

int main()
{
    printf("  in main()\n");
    MyApp::test_normal();
    MyApp::test_exception();
    return 0;
}

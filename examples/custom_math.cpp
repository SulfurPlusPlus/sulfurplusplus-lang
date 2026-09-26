// Custom C++ library to be called from SFPP via FFI
#include <cmath>
#include <cstring>
#include <cstdlib>

extern "C" {
    // Basic math
    long long add(long long a, long long b) { return a + b; }
    long long multiply(long long a, long long b) { return a * b; }
    long long divide(long long a, long long b) { return b != 0 ? a / b : 0; }
    long long power(long long base, long long exp) { 
        long long result = 1;
        for (long long i = 0; i < exp; ++i) result *= base;
        return result;
    }
    
    // Array operations
    long long sum_array(long long* arr, int size) {
        long long sum = 0;
        for (int i = 0; i < size; i++) sum += arr[i];
        return sum;
    }
    
    long long average_array(long long* arr, int size) {
        if (size == 0) return 0;
        long long sum = 0;
        for (int i = 0; i < size; i++) sum += arr[i];
        return sum / size;
    }
    
    // String manipulation
    int string_length(const char* s) {
        return s ? std::strlen(s) : 0;
    }
    
    void string_reverse(char* s) {
        if (!s) return;
        int len = std::strlen(s);
        for (int i = 0; i < len / 2; ++i) {
            char tmp = s[i];
            s[i] = s[len - 1 - i];
            s[len - 1 - i] = tmp;
        }
    }
    
    // Factorial
    long long factorial(int n) {
        if (n <= 1) return 1;
        long long result = 1;
        for (int i = 2; i <= n; i++) result *= i;
        return result;
    }
    
    // Fibonacci
    long long fibonacci(int n) {
        if (n <= 1) return n;
        long long a = 0, b = 1;
        for (int i = 2; i <= n; ++i) {
            long long tmp = a + b;
            a = b;
            b = tmp;
        }
        return b;
    }
    
    // Struct example
    struct Point {
        long long x, y;
    };
    
    struct Point* make_point(long long x, long long y) {
        struct Point* p = new Point();
        p->x = x;
        p->y = y;
        return p;
    }
    
    long long distance(struct Point* a, struct Point* b) {
        long long dx = a->x - b->x;
        long long dy = a->y - b->y;
        return std::sqrt(dx * dx + dy * dy);
    }
    
    // Memory allocation for struct
    struct Point* create_point(long long x, long long y) {
        struct Point* p = new Point();
        p->x = x;
        p->y = y;
        return p;
    }
    
    void free_point(struct Point* p) {
        delete p;
    }
    
    // String duplication
    char* strdup(const char* s) {
        return s ? ::strdup(s) : nullptr;
    }
}
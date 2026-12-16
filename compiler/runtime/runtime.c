#include <math.h>
#include <stdint.h>
#include <stdio.h>

void unilang_print_int(int64_t v) {
    printf("[PRINT] %lld\n", (long long)v);
    fflush(stdout);
}

void unilang_print_float(double v) {
    printf("[PRINT] %.6f\n", v);
    fflush(stdout);
}

void unilang_print_bool(int64_t v) {
    printf("[PRINT] %s\n", v ? "true" : "false");
    fflush(stdout);
}

void unilang_emit_point2(double x, double y1) {
    printf("[POINT] [%.10g, %.10g]\n", x, y1);
    fflush(stdout);
}

void unilang_emit_point3(double x, double y1, double y2) {
    printf("[POINT] [%.10g, %.10g, %.10g]\n", x, y1, y2);
    fflush(stdout);
}

void unilang_emit_point4(double x, double y1, double y2, double y3) {
    printf("[POINT] [%.10g, %.10g, %.10g, %.10g]\n", x, y1, y2, y3);
    fflush(stdout);
}

double unilang_sqrt(double x) {
    return sqrt(x);
}

double unilang_sin(double x) {
    return sin(x);
}

double unilang_cos(double x) {
    return cos(x);
}

double unilang_abs_f(double x) {
    return fabs(x);
}

int64_t unilang_abs_i(int64_t x) {
    return x < 0 ? -x : x;
}
